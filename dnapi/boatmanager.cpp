#include "boatmanager.h"
#include "dncore.h"
#include <QQmlEngine>
#include <QTimer>
#include <QSettings>

BoatManager::BoatManager(QObject* parent, DNCore *core): QObject(parent),
    _activeBoat(0),
    _GCSHearbeatTimer(new QTimer(this))
{
    _core = core;

    boatItemModel = new QStandardItemModel();
    QStringList label = {"name", "Primary", "Secondary"};
    boatItemModel->setHorizontalHeaderLabels(label);
    init();

    (void) connect(_GCSHearbeatTimer, &QTimer::timeout, this, &BoatManager::_sendGCSHeartbeat);

    _GCSHearbeatTimer->setSingleShot(false);
    _GCSHearbeatTimer->setInterval(_heartbeatTimeoutMSecs);



}

BoatManager::~BoatManager()
{
    delete boatItemModel;

}

void BoatManager::init()
{

    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    qDebug()<<"BoatManager::init(): Initiating...";

    QSettings settings;
    // Is the group even there?
    if (settings.contains(settingsRoot() + "/count")) {
        const int count = settings.value(settingsRoot() + "/count").toInt();
        for (int i = 0; i < count; i++) {
            const QString root = settingsRoot() + QStringLiteral("/Link%1").arg(i);

            const QString boatname = settings.value(root + "/name").toString();
            int ID = settings.value(root+"/id").toInt();
            QString boatPIP = settings.value(root+"/PIP").toString();
            QString boatSIP = settings.value(root+"/SIP").toString();

            BoatItem* boat = new BoatItem(this, _core);
            boat->setID(ID);
            boat->setName(boatname);
            boat->setPIP(boatPIP);
            boat->setSIP(boatSIP);
            _boatList.append(boat);

            _boatListModel.append(boat);

            int current = boatItemModel->rowCount();
            QStandardItem* item1 = new QStandardItem(boatname);
            QStandardItem* item2 = new QStandardItem(QString("SB"));
            item2->setData(boatPIP);
            item2->setBackground(QBrush(QColor(120,0,0)));
            QStandardItem* item3 = new QStandardItem(QString("SB"));
            item3->setData(boatSIP);
            item3->setBackground(QBrush(QColor(120,0,0)));
            boatItemModel->setItem(current,0,item1);
            boatItemModel->setItem(current,1,item2);
            boatItemModel->setItem(current,2,item3);

            connect(boat, &BoatItem::nameChanged, this, &BoatManager::onBoatNameChange);
            connect(boat, &BoatItem::IPChanged, _core->networkManager(), &NetworkManager::onIPChanged);
            connect(boat, &BoatItem::restartServiceSignal, this, &BoatManager::onRestartService);
            connect(boat, &BoatItem::rebootSignal, this, &BoatManager::onReboot);
            connect(boat, &BoatItem::stopServiceSignal, this, &BoatManager::onStopService);
            connect(boat, &BoatItem::updateSignal, this, &BoatManager::onUpdate);
            //connect(boat, &BoatItem::disconnected, this, &BoatManager::onDisonnected);


            connect(boat, &BoatItem::connectionChanged, this, &BoatManager::connectionChanged);

            qDebug()<<"  - Add boat: ID:"<<ID<<", name:"<<boatname ;


        }
    }
    if(_boatList.size() == 0){
        addBoat();
        qDebug()<<"add boat";
    }

    if(_boatList.size() > 0){
        _activeBoat = _boatList[0];
    }
    _GCSHearbeatTimer->start();
    qDebug()<<"BoatManager::init(): Initiate complete";
}

void BoatManager::addBoat()
{

    QVector<bool> indexfree(240, true);
    int index = 1;
    for(int i = 1; i< size(); i++){
        indexfree[getBoatbyIndex(i)->ID()] = false;

    }
    for(int i =1; i<240; i++){
        if(indexfree[i] == true){
            index = i;

            break;
        }
    }



    BoatItem* boat = new BoatItem(this, _core);
    QQmlEngine::setObjectOwnership(boat, QQmlEngine::CppOwnership);
    boat->setID(index);
    boat->setName("unknown");
    boat->setPIP("");
    boat->setSIP("");
    _boatList.append(boat);

    _boatListModel.append(boat);
    emit onboatListModelChanged(&_boatListModel);
    emit boatAdded();

    int current = boatItemModel->rowCount();
    QStandardItem* item1 = new QStandardItem("unknown");
    QStandardItem* item2 = new QStandardItem(QString("SB"));
    item2->setData("");
    item2->setBackground(QBrush(QColor(120,0,0)));
    QStandardItem* item3 = new QStandardItem(QString("SB"));
    item3->setData("");
    item3->setBackground(QBrush(QColor(120,0,0)));
    boatItemModel->setItem(current,0,item1);
    boatItemModel->setItem(current,1,item2);
    boatItemModel->setItem(current,2,item3);

    connect(boat, &BoatItem::nameChanged, this, &BoatManager::onBoatNameChange);
    connect(boat, &BoatItem::IPChanged, _core->networkManager(), &NetworkManager::onIPChanged);
    connect(boat, &BoatItem::restartServiceSignal, this, &BoatManager::onRestartService);
    connect(boat, &BoatItem::rebootSignal, this, &BoatManager::onReboot);
    connect(boat, &BoatItem::stopServiceSignal, this, &BoatManager::onStopService);
    connect(boat, &BoatItem::updateSignal, this, &BoatManager::onUpdate);
    //connect(boat, &BoatItem::disconnected, this, &BoatManager::onDisonnected);

    connect(boat, &BoatItem::connectionChanged, this, &BoatManager::connectionChanged);


    QSettings settings;
    settings.remove(settingsRoot());

    int trueCount = 0;
    for (int i = 0; i < _boatList.count(); i++) {
        BoatItem* boat = _boatList[i];
        if (!boat) {
            qDebug() << "Internal error for link configuration in LinkManager";
            continue;
        }

        const QString root = settingsRoot() + QStringLiteral("/Link%1").arg(trueCount++);
        settings.setValue(root + "/name", boat->name());
        settings.setValue(root + "/id", boat->ID());
        settings.setValue(root + "/PIP", boat->PIP());
        settings.setValue(root + "/SIP", boat->SIP());

    }

    const QString root = QString(settingsRoot());
    settings.setValue(root + "/count", trueCount);



}

void BoatManager::deleteBoat(int index)
{
    int ID = getIndexbyID(index);
    _boatListModel.removeAt(index);
    delete _boatList[index];
    _boatList.removeAt(index);

    saveSettings();


    for(int i = 0; i < _core->videoManager()->count(); i++){
        if(_core->videoManager()->getVideoItem(i)->boatID() == ID){
            _core->videoManager()->getVideoItem(i)->stop();
        }
    }

    boatItemModel->removeRows(index,1);
    if(_boatList.size() > 0){
        _activeBoat = _boatList[0];
    }
}

BoatItem* BoatManager::getBoatbyIndex(int index)
{
    if(index >= _boatList.size()){
        return 0;
    }
    return _boatList[index];
}

BoatItem* BoatManager::getBoatbyID(int ID)
{

    for(int i = 0; i<_boatList.size(); i++){
        if(_boatList[i]->ID() == ID){
            return _boatList[i];
        }
    }
    return 0;
}

int BoatManager::getIDbyInex(int index)
{
    if(_boatList.size() == 0){
        return -1;
    }
    return _boatList[index]->ID();
}

int BoatManager::getIndexbyID(int ID)
{
    for(int i = 0; i < _boatList.size(); i++){
        if(_boatList[i]->ID() == ID){
            return i;
        }
    }
    return -1;
}

void BoatManager::setActiveBoatbyIndex(int index)
{
    _activeBoat = getBoatbyIndex(index);
    emit activeBoatChanged();
}

QString BoatManager::CurrentIP(QString boatname)
{
    for(int i = 0; i<_boatList.size(); i++){
        if(_boatList[i]->name() == boatname){
            return _boatList[i]->currentIP();
        }
    }
    return QString();
}



int BoatManager::size()
{
    return _boatList.size();
}

void BoatManager::onBoatNameChange(int ID, QString newname)
{
    saveSettings();
    qDebug()<<"changename! ID:"<<ID;
}



void BoatManager::onRestartService(uint8_t boatID)
{
    QByteArray bt;
    uint8_t commandType = 0;

    bt.append(boatID);
    bt.append(commandType);

    BoatItem* boat = getBoatbyID(boatID);

    // message type use raw
    emit sendMsgbyID(boatID, 9, bt);

}

void BoatManager::onReboot(uint8_t boatID)
{
    QByteArray bt;
    uint8_t commandType = 1;

    bt.append(boatID);
    bt.append(commandType);

    // message type use raw
    emit sendMsgbyID(boatID, 9, bt);
}

void BoatManager::onStopService(uint8_t boatID)
{
    QByteArray bt;
    uint8_t commandType = 2;

    bt.append(boatID);
    bt.append(commandType);

    // message type use raw
    emit sendMsgbyID(boatID, 9, bt);
}

void BoatManager::onUpdate(uint8_t boatID)
{
    QByteArray bt;
    uint8_t commandType = 3;

    bt.append(boatID);
    bt.append(commandType);

    // message type use raw
    emit sendMsgbyID(boatID, 9, bt);
}

void BoatManager::saveSettings()
{
    QSettings settings;

    qDebug() << "Current Organization Name:" << QCoreApplication::organizationName();
    qDebug() << "Current Application Name:" << QCoreApplication::applicationName();
    // 如果你想看實際存檔的路徑（非常有用）
    qDebug() << "Settings file path:" << settings.fileName();
    settings.remove(settingsRoot());


    int trueCount = 0;
    for (int i = 0; i < _boatList.count(); i++) {
        BoatItem* boat = _boatList[i];
        if (!boat) continue;
        qDebug() << QString("Link %1 Data:").arg(trueCount)
                 << "Name:" << boat->name()
                 << "ID:" << boat->ID()
                 << "PIP:" << boat->PIP()
                 << "SIP:" << boat->SIP();
        const QString root = settingsRoot() + QStringLiteral("/Link%1").arg(trueCount++);
        settings.setValue(root + "/name", boat->name());
        settings.setValue(root + "/id", boat->ID());
        settings.setValue(root + "/PIP", boat->PIP());
        settings.setValue(root + "/SIP", boat->SIP());
        qDebug()<<"PIP to save:"<<boat->PIP();
    }
    settings.setValue(settingsRoot() + "/count", trueCount);

    qDebug() << "Settings saved, boat count:" << trueCount;

}

void BoatManager::_sendGCSHeartbeat()
{

    // 獲取 Link 指標（建議先檢查，避免在迴圈內反覆調用單例獲取函數）
    auto linkMgr = LinkManager::instance();
    SharedLinkInterfacePtr primaryLink = linkMgr->mavlinkPrimaryUDPLink();
    SharedLinkInterfacePtr secondaryLink = linkMgr->mavlinkSecondaryUDPLink();

    uint8_t payload[251];
    memset(payload, 0, sizeof(payload));

    for (BoatItem* boat : _boatList) {
        if (!boat) continue;
        mavlink_message_t message{};

        // --- 處理 Primary Link ---
        if (primaryLink) {
            mavlink_msg_custom_legacy_wrapper_pack_chan(
                1, 2, primaryLink->mavlinkChannel(), &message,
                1, 1, 0, 0, payload
                );

            QString pIP = boat->PIP();
            if (!pIP.isEmpty()) {
                emit gcsHeartbeatSent(true);
                emit sendMsg(QHostAddress(pIP), primaryLink.get(), message);
            }
        }

        // --- 處理 Secondary Link ---
        if (secondaryLink) {
            // 如果內容沒變，且 Channel 相同，甚至不需要重新 pack
            // 但如果 Channel 不同，MAVLink 的序列號(Sequence)會不正確，所以建議重新 pack
            mavlink_msg_custom_legacy_wrapper_pack_chan(
                1, 2, secondaryLink->mavlinkChannel(), &message,
                1, 1, 0, 0, payload
                );

            QString sIP = boat->SIP();
            if (!sIP.isEmpty()) {
                emit gcsHeartbeatSent(false);
                emit sendMsg(QHostAddress(sIP), secondaryLink.get(), message);
            }
        }
    }
}
