#include "networkmanager.h"
#include "dncore.h"
#include <QQmlEngine>
#include "configmanager.h"
#include "MAVLinkProtocol.h"
#include "UDPLink.h"
#include "LinkHealthLogger.h"
#include <QElapsedTimer>
#include <QNetworkDatagram>
#include <QSettings>
#include <cstring>


Q_LOGGING_CATEGORY(NetworkManagerLog, "Lighthouse.dnapi.networkmanager")

// primary port: 14560
// secondary port: 14561


uint8_t getTargetSystemId(const mavlink_message_t* msg) {
    // 獲取該訊息的定義（需要確認你的 MAVLink 庫有生成預定義的訊息表）
    const mavlink_msg_entry_t* entry = mavlink_get_msg_entry(msg->msgid);

    if (entry && entry->target_system_ofs != 255) {
        // 如果這個訊息有定義 target_system 的偏移量
        return _MAV_PAYLOAD(msg)[entry->target_system_ofs];
    }

    // 如果是廣播訊息 (如 Heartbeat) 或未知訊息，回傳 0
    return 0;
}

NetworkManager::NetworkManager(QObject *parent, DNCore *core)
    : QObject{parent}
{
    _core = core;
    _healthLogger = new LinkHealthLogger(this);
    QSettings settings;
    _networkDebugEnabled = settings.value(QStringLiteral("NetworkConfigurations/networkDebugEnabled"), false).toBool();

}

void NetworkManager::setNetworkDebugEnabled(bool enabled)
{
    if (_networkDebugEnabled == enabled) {
        return;
    }

    _networkDebugEnabled = enabled;
    QSettings settings;
    settings.setValue(QStringLiteral("NetworkConfigurations/networkDebugEnabled"), enabled);
    emit networkDebugEnabledChanged();
}

void NetworkManager::init()
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    LinkManager* linkManager = LinkManager::instance();
    linkManager->init();

    SharedLinkConfigurationPtr primaryLinkConfig = linkManager->mavlinkPrimaryUDPLink()->linkConfiguration();
    SharedLinkConfigurationPtr secondaryLinkConfg = linkManager->mavlinkSecondaryUDPLink()->linkConfiguration();
    SharedLinkConfigurationPtr forwardLinkConfig = linkManager->mavlinkForwardingLink()->linkConfiguration();
    for(int i = 0; i<_core->boatManager()->boatListModel()->count(); i++){
        qCDebug(NetworkManagerLog, "access boat");
        BoatItem* boat = qobject_cast<BoatItem*>(_core->boatManager()->boatListModel()->get(i));
        qCDebug(NetworkManagerLog, "access boat ok");
        if(boat){
            if(primaryLinkConfig){
                qobject_cast<UDPConfiguration*>(primaryLinkConfig.get())->addHost(boat->PIP(), LinkManager::instance()->primaryUDPPort());
                qCDebug(NetworkManagerLog, "add primary link host");
            }else{
                qCDebug(NetworkManagerLog, "failed to add primary link host, priamry link config not ready");
            }
            if(secondaryLinkConfg){
                qobject_cast<UDPConfiguration*>(secondaryLinkConfg.get())->addHost(boat->SIP(), LinkManager::instance()->secondaryUDPPort());
                qCDebug(NetworkManagerLog, "add secondary link host");
            }else{
                qCDebug(NetworkManagerLog, "failed to add primary link host, priamry link config not ready");
            }
        }
    }
    // add forward client of MP(14550) and QGC(14450)
    QSettings settings;
    QString root = settingsRoot() + QStringLiteral("/forwardLinks");

    if (settings.contains(root + QStringLiteral("/count"))) {
        const int count = settings.value(root + QStringLiteral("/count")).toInt();

        for (int i = 0; i < count; i++) {
            const QString root_ = root + QStringLiteral("/Link%1").arg(i);
            QString addr = settings.value(root_).toString();
            if (!addr.isEmpty()) {
                _forwardConnections.append(addr);
                QStringList parts = addr.split(':');

                if (parts.size() == 2) {
                    QString ip = parts[0];
                    int port = parts[1].toInt();

                    // 執行呼叫
                    qobject_cast<UDPConfiguration*>(forwardLinkConfig.get())->addHost(ip, port);
                }
            }
        }
        emit forwardConnectionsChanged();

    }
    //qobject_cast<UDPConfiguration*>(forwardLinkConfig.get())->addHost("127.0.0.1", 14450);
    //qobject_cast<UDPConfiguration*>(forwardLinkConfig.get())->addHost("127.0.0.1", 14550);

    connect(MAVLinkProtocol::instance(), &MAVLinkProtocol::messageReceived, this, &NetworkManager::_mavlinkMessageReceived);
    connect(_core->boatManager(), &BoatManager::connectionChanged, this, &NetworkManager::_routeChanged);
    connect(_core->boatManager(), &BoatManager::gcsHeartbeatSent, this, &NetworkManager::_gcsHeartbeatSent);

    if (primaryLinkConfig && primaryLinkConfig->link()) {
        connect(primaryLinkConfig->link(), &LinkInterface::datagramReceived,
                this, &NetworkManager::_datagramReceived);
    }
    if (secondaryLinkConfg && secondaryLinkConfg->link()) {
        connect(secondaryLinkConfg->link(), &LinkInterface::datagramReceived,
                this, &NetworkManager::_datagramReceived);
    }
}

void NetworkManager::_gcsHeartbeatSent(bool primary)
{
    if (_healthLogger) {
        _healthLogger->recordHeartbeatSent(primary);
    }
}

void NetworkManager::_routeChanged(int boatId)
{
    BoatItem* boat = _core->boatManager()->getBoatbyID(boatId);
    if (!boat || !_healthLogger) {
        return;
    }

    QElapsedTimer switchTimer;
    switchTimer.start();
    QString nextChannel;
    if (!boat->primaryConnected() && !boat->secondaryConnected() && boat->currentIP() == boat->PIP()) {
        nextChannel = QStringLiteral("FALLBACK_PRIMARY");
    } else if (boat->currentIP() == boat->SIP()) {
        nextChannel = QStringLiteral("SECONDARY");
    } else {
        nextChannel = QStringLiteral("PRIMARY");
    }

    _healthLogger->routeSwitch(_lastActiveChannel, nextChannel,
                               switchTimer.nsecsElapsed() / 1000);
    _lastActiveChannel = nextChannel;
}

void NetworkManager::_datagramReceived(LinkInterface* link, const QByteArray &data,
                                       const QHostAddress &senderAddress, quint16 senderPort)
{
    Q_UNUSED(data)
    Q_UNUSED(senderPort)

    const auto primaryLink = LinkManager::instance()->mavlinkPrimaryUDPLink();
    const bool isPrimary = primaryLink && link == primaryLink.get();
    const auto secondaryLink = LinkManager::instance()->mavlinkSecondaryUDPLink();
    const bool isSecondary = secondaryLink && link == secondaryLink.get();
    if (!isPrimary && !isSecondary) {
        return;
    }

    for (int i = 0; i < _core->boatManager()->size(); ++i) {
        BoatItem* boat = _core->boatManager()->getBoatbyIndex(i);
        if (!boat) {
            continue;
        }

        const QHostAddress expectedAddress(isPrimary ? boat->PIP() : boat->SIP());
        if (!expectedAddress.isNull() && expectedAddress == senderAddress) {
            boat->receivedMsg(isPrimary);
            if (_networkDebugEnabled) {
                qCDebug(NetworkManagerLog) << "Link heartbeat"
                                           << (isPrimary ? "primary" : "secondary")
                                           << "boat" << boat->ID()
                                           << "source" << senderAddress;
            }
            return;
        }
    }

    qCWarning(NetworkManagerLog) << "Unmatched UDP source"
                                 << (isPrimary ? "primary" : "secondary")
                                 << senderAddress;
}

void NetworkManager::addForwardConnection(const QString &address)
{
    // 安全防護：避免加入重複的連線
    if (_forwardConnections.contains(address)) {
        return; // 如果已經存在，直接離開，什麼都不做
    }

    LinkManager* linkManager = LinkManager::instance();
    // 確保 mavlinkForwardingLink 不為空
    if (auto forwardingLink = linkManager->mavlinkForwardingLink()) {
        SharedLinkConfigurationPtr forwardLinkConfig = forwardingLink->linkConfiguration();

        if (forwardLinkConfig) {
            UDPConfiguration* udpConfig = qobject_cast<UDPConfiguration*>(forwardLinkConfig.get());
            if (udpConfig) { // 確保轉型成功
                QStringList parts = address.split(':');
                if (parts.size() == 2) {
                    QString ip = parts[0];
                    int port = parts[1].toInt();
                    udpConfig->addHost(ip, port);
                }
            }
        }
    }

    // 確定沒有重複才加入列表，並觸發更新
    _forwardConnections.append(address);
    emit forwardConnectionsChanged();
    _updateSettings();
}

void NetworkManager::removeForwardConnection(const QString &address)
{
    // removeOne 會移除第一個匹配的項目。如果成功移除會回傳 true
    if (_forwardConnections.removeOne(address)) {

        LinkManager* linkManager = LinkManager::instance();
        if (auto forwardingLink = linkManager->mavlinkForwardingLink()) {
            SharedLinkConfigurationPtr forwardLinkConfig = forwardingLink->linkConfiguration();
            if (forwardLinkConfig) {
                UDPConfiguration* udpConfig = qobject_cast<UDPConfiguration*>(forwardLinkConfig.get());
                if (udpConfig) {
                    udpConfig->removeHost(address);
                }
            }
        }

        // 注意：把這兩行移到 if (forwardLinkConfig) 之外！
        // 因為只要 _forwardConnections 有變動，就必須通知 QML 跟 Settings 更新
        emit forwardConnectionsChanged();
        _updateSettings();
    }
}

void NetworkManager::_updateSettings()
{
    QSettings settings;
    QString root = settingsRoot() + QStringLiteral("/forwardLinks");

    settings.remove(root);

    for (int i = 0; i < _forwardConnections.count(); ++i) {
        QString linkKey = root + QStringLiteral("/Link%1").arg(i);
        settings.setValue(linkKey, _forwardConnections.at(i));
    }
    settings.setValue(root + QStringLiteral("/count"), _forwardConnections.count());
}

void NetworkManager::editForwardConnection(int index, const QString &address)
{
    // 安全防護：確保 index 在合法範圍內
    if (index >= 0 && index < _forwardConnections.size()) {

        QString oldAddress = _forwardConnections[index];

        // 只有當新地址跟原本不同的時候才更新
        if (oldAddress != address) {

            // 防護：如果新的地址已經存在於其他欄位，則拒絕修改（避免出現兩筆一樣的）
            if (_forwardConnections.contains(address)) {
                return;
            }

            LinkManager* linkManager = LinkManager::instance();
            if (auto forwardingLink = linkManager->mavlinkForwardingLink()) {
                SharedLinkConfigurationPtr forwardLinkConfig = forwardingLink->linkConfiguration();

                if (forwardLinkConfig) {
                    UDPConfiguration* udpConfig = qobject_cast<UDPConfiguration*>(forwardLinkConfig.get());
                    if (udpConfig) {
                        // 修正：必須先移除「舊的」連線，而不是移除「新的」連線
                        udpConfig->removeHost(oldAddress);

                        QStringList parts = address.split(':');
                        if (parts.size() == 2) {
                            QString ip = parts[0];
                            int port = parts[1].toInt();
                            udpConfig->addHost(ip, port);
                        }
                    }
                }
            }

            // 更新列表
            _forwardConnections[index] = address;

            // 必須發送訊號通知 QML 畫面更新
            emit forwardConnectionsChanged();
            _updateSettings();
        }
    }
}

void NetworkManager::sendMsg(QHostAddress addr, LinkInterface* link, mavlink_message_t message)
{
    BoatItem* boat = _core->boatManager()->getBoatbyID(1);


    if (!link) {
        qCDebug(NetworkManagerLog) << "sendMsg: link gone!";
        return;
    }

    // 5. 發送

    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    int len = mavlink_msg_to_send_buffer(buffer, &message);
    link->writeBytesThreadSafe(addr, 0, (const char*)buffer, len);
}

void NetworkManager::sendVehicleCommand(uint8_t boatID, uint16_t command,
                                        float param1, float param2, float param3, float param4,
                                        float param5, float param6, float param7)
{
    BoatItem* boat = _core->boatManager()->getBoatbyID(boatID);
    if (!boat) {
        qCWarning(NetworkManagerLog) << "Cannot send vehicle command: unknown boat" << boatID;
        return;
    }

    SharedLinkInterfacePtr link;
    if (boat->primaryConnected()) {
        link = LinkManager::instance()->mavlinkPrimaryUDPLink();
    } else if (boat->secondaryConnected()) {
        link = LinkManager::instance()->mavlinkSecondaryUDPLink();
    }

    const QString ip = boat->currentIP();
    if (!link || ip.isEmpty()) {
        qCWarning(NetworkManagerLog) << "Cannot send vehicle command: no active route for boat"
                                     << boatID << "ip" << ip;
        return;
    }

    mavlink_message_t message{};
    mavlink_msg_command_long_pack_chan(
        1, 2, link->mavlinkChannel(), &message,
        boatID, 1, command, 0,
        param1, param2, param3, param4, param5, param6, param7);
    sendMsg(QHostAddress(ip), link.get(), message);

    if (_networkDebugEnabled) {
        qCInfo(NetworkManagerLog) << "Vehicle command sent" << command
                                  << "boat" << boatID << "ip" << ip;
    }
}

void NetworkManager::sendManualControl(uint8_t boatID, int throttle, int rudder)
{
    BoatItem *boat = _core->boatManager()->getBoatbyID(boatID);
    if (!boat) {
        qCWarning(NetworkManagerLog) << "Cannot send MANUAL_CONTROL: unknown boat" << boatID;
        return;
    }

    SharedLinkInterfacePtr link;
    if (boat->primaryConnected()) {
        link = LinkManager::instance()->mavlinkPrimaryUDPLink();
    } else if (boat->secondaryConnected()) {
        link = LinkManager::instance()->mavlinkSecondaryUDPLink();
    }

    const QString ip = boat->currentIP();
    if (!link || ip.isEmpty()) {
        qCWarning(NetworkManagerLog) << "Cannot send MANUAL_CONTROL: no active route for boat"
                                    << boatID << "ip" << ip;
        return;
    }

    mavlink_message_t message{};
    mavlink_msg_manual_control_pack_chan(
        255, MAV_COMP_ID_MISSIONPLANNER, link->mavlinkChannel(), &message,
        boatID, 0,
        static_cast<int16_t>(qBound(-1000, rudder, 1000)),
        static_cast<int16_t>(qBound(-1000, throttle, 1000)),
        0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    sendMsg(QHostAddress(ip), link.get(), message);

    // Mirror locally generated control packets to configured GCS clients too,
    // so Mission Planner's MAVLink Inspector can observe the transmitted axes.
    const SharedLinkInterfacePtr forwardLink = LinkManager::instance()->mavlinkForwardingLink();
    if (forwardLink) {
        sendMsg(QHostAddress::AnyIPv4, forwardLink.get(), message);
    }
}

void NetworkManager::sendMsgbyID(uint8_t boatID, uint8_t topic, QByteArray command)
{
    BoatItem* boat = _core->boatManager()->getBoatbyID(boatID);

    qDebug()<<"boatID:"<<boat->ID()<<", addr:"<< boat->currentIP()<<", topic: "<<topic<<", "<<"cmd: "<<command;
    if(boat != 0){
        SharedLinkInterfacePtr sharedLink;
        if(command.size()>251){
            qCDebug(NetworkManagerLog) << "command too long!";
            return;
        }
        if(boat->primaryConnected()){
            sharedLink = LinkManager::instance()->mavlinkPrimaryUDPLink();
        }else{
            sharedLink = LinkManager::instance()->mavlinkSecondaryUDPLink();
        }
        if(!sharedLink){
            qCDebug(NetworkManagerLog) << "link loss";
            return;
        }

        uint8_t payload[251];
        memset(payload, 0, sizeof(payload));
        memcpy(payload, command.constData(), command.size());

        mavlink_message_t message{};
        mavlink_msg_custom_legacy_wrapper_pack_chan(
            1,                          // System ID
            2,                          // Component ID
            sharedLink->mavlinkChannel(),
            &message,
            1,                          // Target System
            1,                          // Target Component
            (uint8_t)command.size(),    // 原始資料長度
            topic,
            payload                     // 使用處理過的填充陣列，而非直接用 command.data()
            );

        sendMsg(QHostAddress(boat->currentIP()), sharedLink.get(), message);

    }else{
        qDebug()<<"\u001b[38;5;203m"<<"**Fatal error: NetworkManager::sendMsgbyID boatID outof range:"<<"\033[0m";
    }
}

void NetworkManager::onIPChanged(const int &ID, bool isPrimary)
{
    BoatItem* boat = _core->boatManager()->getBoatbyID(ID);
    qCDebug(NetworkManagerLog, "on ip changed");
    if(!boat){
        qCDebug(NetworkManagerLog, "no boat ID");
        return;
    }
    if(isPrimary){

        SharedLinkConfigurationPtr sharedLinConfig = LinkManager::instance()->mavlinkPrimaryUDPLink()->linkConfiguration();
        if(sharedLinConfig){
            UDPConfiguration* udpConfig = qobject_cast<UDPConfiguration*>(sharedLinConfig.get());
            udpConfig->removeAllHost();
            udpConfig->addHost(boat->PIP(), 14560);
        }
    }else{
        SharedLinkConfigurationPtr sharedLinConfig = LinkManager::instance()->mavlinkSecondaryUDPLink()->linkConfiguration();
        if(sharedLinConfig){
            UDPConfiguration* udpConfig = qobject_cast<UDPConfiguration*>(sharedLinConfig.get());
            udpConfig->removeAllHost();
            udpConfig->addHost(boat->SIP(), 14561);
        }
    }
}

void NetworkManager::parseMsg(const bool &isPrimary, const mavlink_message_t &message)
{
    mavlink_custom_legacy_wrapper_t wrapper;
    mavlink_msg_custom_legacy_wrapper_decode(&message, &wrapper);
    uint8_t topic = wrapper.topic;


    QString msgType = _core->configManager()->messageChar(topic);
    QByteArray data(reinterpret_cast<const char*>(wrapper.payload), wrapper.length);
    //qDebug() << "sysid"<<message.sysid<<","<<topic<<","<<msgType<<", length:"<<wrapper.length;
    quint8 boatID = message.sysid;
    BoatItem* boat = _core->boatManager()->getBoatbyID(boatID);
    if( boat != 0){
        SharedLinkInterfacePtr sharedLink;

        if(boat->primaryConnected()){
            sharedLink = LinkManager::instance()->mavlinkPrimaryUDPLink();
        }else{
            sharedLink = LinkManager::instance()->mavlinkSecondaryUDPLink();
        }
        if(!sharedLink){
            qCDebug(NetworkManagerLog) << "link loss";
            return;
        }

    }
    if(msgType == ConfigManager::msg_heartbeat()){
        uint8_t topic = wrapper.topic;
        //qDebug() << "get heartbeat";

    }else if(msgType == ConfigManager::msg_format()){
        uint8_t topic = wrapper.topic;
        emit setFormat(boatID, data);
    }else if(msgType == ConfigManager::msg_sensor()){
        //qDebug()<<"NetworkManager:: on sensor msg";
        uint8_t topic = wrapper.topic;
        emit sensorMsg(boatID, data);
    }else if(topic == ConfigManager::msg_control){
        uint8_t topic = wrapper.topic;
        emit controlMsg(boatID,data);
    }else if(topic == ConfigManager::msg_detect){
        uint8_t topic = wrapper.topic;
        emit detectMsg(topic,data);
    }else if(topic == ConfigManager::msg_devicestatus){
        uint8_t topic = wrapper.topic;
        emit deviceStatusMsg(topic, data);
    }

    const QString content = QLatin1String(" Received Topic: ")
                            + QChar(topic)
                            + QLatin1String(" Message: ") + QString::number(data.size());
    //qDebug() << content;

}

void NetworkManager::_mavlinkMessageReceived(LinkInterface* link, mavlink_message_t message)
{
    auto linkMgr = LinkManager::instance();
    SharedLinkInterfacePtr forwardLink = linkMgr->mavlinkForwardingLink();
    SharedLinkInterfacePtr primaryLink = linkMgr->mavlinkPrimaryUDPLink();
    SharedLinkInterfacePtr secondaryLink = linkMgr->mavlinkSecondaryUDPLink();

    // 1. 處理 GCS -> Boat (指令下行)
    if (forwardLink && link == forwardLink.get()) {
        if (_networkDebugEnabled &&
            (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST ||
             message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_READ)) {
            qCInfo(NetworkManagerLog) << "PARAM request received from GCS"
                                      << "type" << (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST
                                                       ? "PARAM_REQUEST_LIST" : "PARAM_REQUEST_READ")
                                      << "src" << message.sysid << message.compid
                                      << "target" << static_cast<int>(getTargetSystemId(&message));
        }
        _forwardMessageToBoat(message);
        return;
    }

    // 2. 處理 Boat -> GCS (遙測上行)


    // 3. 判斷來源並更新船隻狀態
    bool isPrimary = (link == primaryLink.get());
    bool isSecondary = (link == secondaryLink.get());

    if (isPrimary || isSecondary) {
        if (_networkDebugEnabled &&
            message.msgid == MAVLINK_MSG_ID_PARAM_VALUE) {
            mavlink_param_value_t paramValue{};
            mavlink_msg_param_value_decode(&message, &paramValue);
            char paramId[sizeof(paramValue.param_id) + 1]{};
            memcpy(paramId, paramValue.param_id, sizeof(paramValue.param_id));
            qCInfo(NetworkManagerLog) << "PARAM_VALUE received from boat"
                                      << "link" << (isPrimary ? "primary" : "secondary")
                                      << "src" << message.sysid << message.compid
                                      << "id" << paramId
                                      << "index/count" << paramValue.param_index << "/" << paramValue.param_count
                                      << "value" << paramValue.param_value;
        }
        // Keep sysid as a compatibility fallback for deployments where the
        // sender address is translated or differs from the configured IP.
        BoatItem* boat = _core->boatManager()->getBoatbyID(message.sysid);
        if (boat) {
            boat->receivedMsg(isPrimary);
        }

        uint8_t buffer[MAVLINK_MAX_PACKET_LEN]{};
        const qint64 packetBytes = mavlink_msg_to_send_buffer(buffer, &message);
        const bool active = boat &&
            ((_lastActiveChannel == QStringLiteral("PRIMARY") && isPrimary) ||
             (_lastActiveChannel == QStringLiteral("SECONDARY") && isSecondary) ||
             (_lastActiveChannel == QStringLiteral("FALLBACK_PRIMARY") && isPrimary));
        if (_healthLogger) {
            _healthLogger->recordRx(isPrimary, message, packetBytes, active);
        }

        // 透過 sysid 讓對應的 BoatItem 知道自己在哪條 Link 收到包，藉此更新連線狀態
        if (message.msgid == MAVLINK_MSG_ID_CUSTOM_LEGACY_WRAPPER) {
            //qDebug() << "Received Wrapper from System ID:" << message.sysid;
            parseMsg(isPrimary, message);
        }else{
            if (!forwardLink) {
                if (message.msgid == MAVLINK_MSG_ID_PARAM_VALUE &&
                    _networkDebugEnabled) {
                    qCWarning(NetworkManagerLog) << "PARAM_VALUE received but forwarding link is unavailable";
                } else {
                    qCDebug(NetworkManagerLog) << "Forward link unavailable";
                }
            } else {
                // 注意：這裡應填入 GCS 的實際 IP，或確保 sendMsg 內部會處理 Link 的目標地址
                // 如果 forwardLink 是對應到 127.0.0.1，這裡建議明確指定
                sendMsg(QHostAddress::AnyIPv4, forwardLink.get(), message);
                if (message.msgid == MAVLINK_MSG_ID_PARAM_VALUE &&
                    _networkDebugEnabled) {
                    qCInfo(NetworkManagerLog) << "PARAM_VALUE forwarded to GCS clients";
                }
            }
        }
    }
}

void NetworkManager::_forwardMessageToBoat(mavlink_message_t message)
{
    QList<BoatItem*> targetBoats;
    bool isBroadcast = (message.msgid == MAVLINK_MSG_ID_HEARTBEAT ||
                            message.msgid == MAVLINK_MSG_ID_GPS_RTCM_DATA ||
                            message.msgid == MAVLINK_MSG_ID_GPS_INJECT_DATA ||
                            message.msgid == MAVLINK_MSG_ID_STATUSTEXT);

    if (isBroadcast) {
        for (int i = 0; i < _core->boatManager()->size(); ++i) {
            targetBoats.append(_core->boatManager()->getBoatbyIndex(i));
        }
    }else{
        uint8_t targetSysID = getTargetSystemId(&message);

        // 取得所有需要發送的目標船隻

        if (targetSysID == 0) {
            // 廣播：加入所有船
            for (int i = 0; i < _core->boatManager()->size(); ++i) {
                targetBoats.append(_core->boatManager()->getBoatbyIndex(i));
            }
        } else {
            // 定向：只加入特定 ID 的船
            BoatItem* boat = _core->boatManager()->getBoatbyID(targetSysID);
            if (boat) targetBoats.append(boat);
        }
    }

    if (_networkDebugEnabled &&
        (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST ||
         message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_READ)) {
        qCInfo(NetworkManagerLog) << "PARAM request routing"
                                  << "type" << (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST
                                                   ? "PARAM_REQUEST_LIST" : "PARAM_REQUEST_READ")
                                  << "target" << static_cast<int>(getTargetSystemId(&message))
                                  << "candidate boats" << targetBoats.size();
    }


    // 統一發送處理
    for (BoatItem* boat : targetBoats) {
        if (!boat) continue;

        // 決定使用哪條 Link
        SharedLinkInterfacePtr sharedLink;
        if (boat->primaryConnected()) {
            sharedLink = LinkManager::instance()->mavlinkPrimaryUDPLink();
        } else if (boat->secondaryConnected()) {
            sharedLink = LinkManager::instance()->mavlinkSecondaryUDPLink();
        }else{
            continue;
        }

        if (!sharedLink) {
            qCDebug(NetworkManagerLog) << "Boat" << boat->ID() << "has no active link";
            continue;
        }

        QString ip = boat->currentIP();
        if (!ip.isEmpty()) {
            if (_networkDebugEnabled &&
                (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST ||
                 message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_READ)) {
                qCInfo(NetworkManagerLog) << "PARAM request forwarded to boat"
                                          << boat->ID() << "ip" << ip
                                          << "link" << (boat->primaryConnected() ? "primary" : "secondary");
            }
            sendMsg(QHostAddress(ip), sharedLink.get(), message);
        } else if (_networkDebugEnabled &&
                   (message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_LIST ||
                    message.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_READ)) {
            qCWarning(NetworkManagerLog) << "PARAM request not sent: boat IP is empty" << boat->ID();
        }
    }
}
