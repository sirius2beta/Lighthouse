#pragma once

#include <QObject>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTimer>
#include <QMap>
#include <QByteArray>

class EspDeviceManager : public QObject
{
    Q_OBJECT

public:
    // 定義三台 ESP32-S3 對應的功能角色
    enum class DeviceRole {
        Winch,      // 絞盤控制
        MavControl,      // mavlink控制
        Sensor      // 感測器模組
    };
    Q_ENUM(DeviceRole)

    explicit EspDeviceManager(QObject *parent = nullptr);
    ~EspDeviceManager() override;

    // 註冊硬體序號與功能的對應關係（建議在啟動掃描前呼叫）
    void registerDevice(const QString &serialNumber, DeviceRole role);

    // 啟動與停止背景自動掃描（支援熱插拔）
    void startAutoConnect(int intervalMs = 1500);
    void stopAutoConnect();

    // 查詢特定功能是否已連線
    bool isConnected(DeviceRole role) const;

    // 傳送資料給指定功能的 ESP32-S3
    bool sendData(DeviceRole role, const QByteArray &data);

    // 輔助工具：將系統上所有偵測到的 USB 序列埠資訊印出（方便初次取得序號）
    static void dumpAllSerialPorts();

signals:
    void deviceConnected(DeviceRole role, const QString &portName);
    void deviceDisconnected(DeviceRole role);
    void dataReceived(DeviceRole role, const QByteArray &data);
    void errorOccurred(DeviceRole role, const QString &errorString);

private slots:
    void scanAndConnect();

private:
    void handleReadyRead(DeviceRole role);
    void handleSerialError(DeviceRole role, QSerialPort::SerialPortError error);
    void closeAndRemovePort(DeviceRole role);

    QTimer *m_scanTimer = nullptr;
    QMap<QString, DeviceRole> m_serialToRoleMap;      // 序號 -> 功能對照表
    QMap<DeviceRole, QSerialPort*> m_activePorts;     // 功能 -> 已開啟的 SerialPort 實例
};
