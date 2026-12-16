#include "dncore.h"
#include <QQmlEngine>

DNCore::DNCore(QObject *parent, QString config)
    : QObject{parent},
      _config(config)
{


    _espDeviceManager = new EspDeviceManager(this);
    // 如果要確認新的esp設備
    //_espDeviceManager->dumpAllSerialPorts();

    _configManager = new ConfigManager();
    _networkManager = new NetworkManager(this, this);
    _boatManager = new BoatManager(this, this);
    _videoManager = new DNVideoManager(this, this);
    _sensorManager = new SensorManager(this, this);
    _controlManager = new ControlManager(this, this);
    _joystickControlManager = new JoystickControlManager(this, this);
    _aquaGraph = new AquaGraph(this, this);
    _marineDatabase = MarineDatabase::instance();
    _logHttpClient = new LogHttpClient(this, this);

    connect(_networkManager, &NetworkManager::setFormat, _videoManager, &DNVideoManager::setVideoFormat);
    connect(_networkManager, &NetworkManager::detectMsg, _videoManager, &DNVideoManager::onDetectMsg);
    connect(_boatManager, &BoatManager::connectionChanged, _videoManager, &DNVideoManager::connectionChanged);
    connect(_boatManager, &BoatManager::boatAdded, _videoManager, &DNVideoManager::onBoatAdded);
    connect(_boatManager, &BoatManager::sendMsgbyID, _networkManager, &NetworkManager::sendMsgbyID);
    connect(_boatManager, &BoatManager::sendMsg, _networkManager, &NetworkManager::sendMsg);
    connect(_networkManager, &NetworkManager::sensorMsg, _sensorManager, &SensorManager::onSensorMsg);
    connect(_networkManager, &NetworkManager::controlMsg, _controlManager, &ControlManager::onControlMsg);
    connect(_videoManager, &DNVideoManager::sendMsgbyID, _networkManager, &NetworkManager::sendMsgbyID);
    connect(_sensorManager, &SensorManager::dataReceived, _marineDatabase, &MarineDatabase::handleDataUpdate);
    connect(qApp, &QCoreApplication::aboutToQuit, _marineDatabase, &MarineDatabase::closeConnection);
    connect(_marineDatabase, &MarineDatabase::getLatestLog, _logHttpClient, &LogHttpClient::fetchLatestLog);
    connect(_logHttpClient, &LogHttpClient::latestLogReceived, _marineDatabase, &MarineDatabase::handleLatestLog);
    connect(_boatManager, &BoatManager::connectionChanged, _logHttpClient, &LogHttpClient::onConnectionChanged);
    init();
}

DNCore::~DNCore(){
    delete _boatManager;
}

void DNCore::init()
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    _videoManager->init();
    _sensorManager->init();
    _networkManager->init();
    _controlManager->init();

}


