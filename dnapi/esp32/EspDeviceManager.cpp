#include "EspDeviceManager.h"
#include <QDebug>

// Espressif (樂鑫) 官方原生 USB VID
static constexpr quint16 ESPRESSIF_VID = 0x303A;

EspDeviceManager::EspDeviceManager(QObject *parent)
    : QObject(parent)
    , m_scanTimer(new QTimer(this))
{
    connect(m_scanTimer, &QTimer::timeout, this, &EspDeviceManager::scanAndConnect);

    registerDevice("14:C1:9F:32:26:E0", EspDeviceManager::DeviceRole::Winch);
    registerDevice("B8:1F:3F:C5:82:A0", EspDeviceManager::DeviceRole::MavControl);
    registerDevice("7C9EBD48E5F6", EspDeviceManager::DeviceRole::Sensor);

    // 步驟 3：監聽連線狀態與接收資料
    QObject::connect(this, &EspDeviceManager::deviceConnected,
                     [](EspDeviceManager::DeviceRole role, const QString &portName) {
                         qDebug() << "設備上線 -> Role:" << static_cast<int>(role) << "位於" << portName;
                     });

    QObject::connect(this, &EspDeviceManager::deviceDisconnected,
                     [](EspDeviceManager::DeviceRole role) {
                         qDebug() << "設備離線 -> Role:" << static_cast<int>(role) << "等待重新插回...";
                     });

    QObject::connect(this, &EspDeviceManager::dataReceived,
                     [](EspDeviceManager::DeviceRole role, const QByteArray &data) {
                         qDebug() << "收到來自 Role" << static_cast<int>(role) << "的資料:" << data;
                     });
    startAutoConnect(1500);
}

EspDeviceManager::~EspDeviceManager()
{
    stopAutoConnect();
    const auto roles = m_activePorts.keys();
    for (DeviceRole role : roles) {
        closeAndRemovePort(role);
    }
}

void EspDeviceManager::registerDevice(const QString &serialNumber, DeviceRole role)
{
    // 統一轉大寫並去除空白，避免大小寫比對失誤
    m_serialToRoleMap.insert(serialNumber.trimmed().toUpper(), role);
}

void EspDeviceManager::startAutoConnect(int intervalMs)
{
    scanAndConnect(); // 啟動時立即掃描一次，不需等待第一個週期
    m_scanTimer->start(intervalMs);
}

void EspDeviceManager::stopAutoConnect()
{
    if (m_scanTimer->isActive()) {
        m_scanTimer->stop();
    }
}

bool EspDeviceManager::isConnected(DeviceRole role) const
{
    auto it = m_activePorts.constFind(role);
    return (it != m_activePorts.constEnd() && it.value()->isOpen());
}

bool EspDeviceManager::sendData(DeviceRole role, const QByteArray &data)
{
    auto it = m_activePorts.constFind(role);
    if (it == m_activePorts.constEnd() || !it.value()->isOpen()) {
        return false;
    }

    qint64 bytesWritten = it.value()->write(data);
    return (bytesWritten == data.size());
}

void EspDeviceManager::dumpAllSerialPorts()
{
    qDebug() << "=== 系統可用序列埠清單 ===";
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : ports) {
        qDebug() << "Port:" << info.portName()
                 << "| VID:" << (info.hasVendorIdentifier() ? QString("0x%1").arg(info.vendorIdentifier(), 4, 16, QChar('0')).toUpper() : "N/A")
                 << "| PID:" << (info.hasProductIdentifier() ? QString("0x%1").arg(info.productIdentifier(), 4, 16, QChar('0')).toUpper() : "N/A")
                 << "| SerialNumber:" << info.serialNumber()
                 << "| Description:" << info.description();
    }
    qDebug() << "==========================";
}

void EspDeviceManager::scanAndConnect()
{
    // 若三台設備都已全部連線，直接跳過掃描節省資源
    if (m_activePorts.size() >= m_serialToRoleMap.size() && !m_serialToRoleMap.isEmpty()) {
        return;
    }

    const auto availablePorts = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : availablePorts) {
        // 1. 過濾非 Espressif 原生 USB 裝置（若使用自訂 VID 可修改或移除此判斷）
        if (!info.hasVendorIdentifier() || info.vendorIdentifier() != ESPRESSIF_VID) {
            continue;
        }

        // 2. 取得並比對晶片唯一序號
        QString sn = info.serialNumber().trimmed().toUpper();
        if (sn.isEmpty() || !m_serialToRoleMap.contains(sn)) {
            continue;
        }

        DeviceRole role = m_serialToRoleMap.value(sn);

        // 3. 若該功能已經在連線中，跳過
        if (isConnected(role)) {
            continue;
        }

        // 4. 建立並設定 QSerialPort
        QSerialPort *serial = new QSerialPort(info, this);
        serial->setBaudRate(QSerialPort::Baud115200); // 原生 USB CDC 不受限於此速率，但需設定標準值
        serial->setDataBits(QSerialPort::Data8);
        serial->setParity(QSerialPort::NoParity);
        serial->setStopBits(QSerialPort::OneStop);
        serial->setFlowControl(QSerialPort::NoFlowControl);

        if (serial->open(QIODevice::ReadWrite)) {
            // 關鍵：防止部分 ESP32-S3 開發板因 DTR/RTS 狀態變化觸發自動 Reset 進入 Bootloader
            serial->setDataTerminalReady(true);
            serial->setRequestToSend(false);

            // 綁定資料接收與異常斷線訊號
            connect(serial, &QSerialPort::readyRead, this, [this, role]() {
                handleReadyRead(role);
            });

            connect(serial, &QSerialPort::errorOccurred, this, [this, role](QSerialPort::SerialPortError error) {
                handleSerialError(role, error);
            });

            m_activePorts.insert(role, serial);
            qInfo() << "[ESP32 Connected] Role:" << static_cast<int>(role)
                    << "Port:" << info.portName()
                    << "SN:" << sn;

            emit deviceConnected(role, info.portName());
        } else {
            qWarning() << "[ESP32 Open Failed] Port:" << info.portName()
                       << "Error:" << serial->errorString();
            serial->deleteLater();
        }
    }
}

void EspDeviceManager::handleReadyRead(DeviceRole role)
{
    auto it = m_activePorts.constFind(role);
    if (it == m_activePorts.constEnd()) {
        return;
    }

    QByteArray payload = it.value()->readAll();
    if (!payload.isEmpty()) {
        emit dataReceived(role, payload);
    }
}

void EspDeviceManager::handleSerialError(DeviceRole role, QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError) {
        return;
    }

    auto it = m_activePorts.constFind(role);
    QString errMsg = (it != m_activePorts.constEnd()) ? it.value()->errorString() : "Unknown Serial Error";
    emit errorOccurred(role, errMsg);

    // ResourceError 代表 USB 線被拔除或設備突然斷電重置
    if (error == QSerialPort::ResourceError || error == QSerialPort::PermissionError) {
        qWarning() << "[ESP32 Disconnected] Role:" << static_cast<int>(role) << "Reason:" << errMsg;
        closeAndRemovePort(role);
        emit deviceDisconnected(role);
    }
}

void EspDeviceManager::closeAndRemovePort(DeviceRole role)
{
    auto it = m_activePorts.find(role);
    if (it != m_activePorts.end()) {
        QSerialPort *serial = it.value();
        m_activePorts.erase(it);

        if (serial->isOpen()) {
            serial->close();
        }
        serial->deleteLater();
    }
}
