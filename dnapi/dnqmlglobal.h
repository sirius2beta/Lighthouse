#ifndef DNQMLGLOBAL_H
#define DNQMLGLOBAL_H

#include <QObject>

#include "boatmanager.h"
#include "networkmanager.h"
#include "dnvideomanager.h"
#include "sensormanager.h"
#include "controlmanager.h"
#include "aquagraph.h"
#include "marinedatabase.h"
#include "joystickcontrolmanager.h"
class DNCore;

class DNQmlGlobal : public QObject
{
    Q_OBJECT



public:
    explicit DNQmlGlobal(QObject *parent = nullptr, DNCore* core = nullptr);

    Q_INVOKABLE QString programName() const {return _programName;}

    Q_PROPERTY(QString programName READ programName CONSTANT);
    Q_PROPERTY(NetworkManager* networkManager READ networkManager CONSTANT);
    Q_PROPERTY(BoatManager* boatManager READ boatManager CONSTANT);
    Q_PROPERTY(DNVideoManager* videoManager READ videoManager CONSTANT);
    Q_PROPERTY(SensorManager* sensorManager READ sensorManager CONSTANT);
    Q_PROPERTY(ControlManager* controlManager READ controlManager CONSTANT);
    Q_PROPERTY(AquaGraph* aquaGraph READ aquaGraph CONSTANT);
    Q_PROPERTY(MarineDatabase* marineDatabase READ marineDatabase CONSTANT);
    Q_PROPERTY(JoystickControlManager* joystickControlManager READ joystickControlManager CONSTANT);
    Q_PROPERTY(int boatListmodel READ boatListmodel CONSTANT)

    NetworkManager* networkManager() { return _networkManager; }
    BoatManager* boatManager() { return _boatManager; }
    DNVideoManager* videoManager() { return _videoManager; }
    SensorManager* sensorManager() {return _sensorManager;}
    ControlManager* controlManager() { return _controlManager;}
    AquaGraph* aquaGraph(){ return _aquaGraph; }
    MarineDatabase* marineDatabase() { return MarineDatabase::instance();}
    JoystickControlManager* joystickControlManager() { return _joystickControlManager; }
    int boatListmodel() const {return 0;}
signals:
private:
    DNCore* _core;
    NetworkManager* _networkManager = nullptr;
    BoatManager* _boatManager = nullptr;
    DNVideoManager* _videoManager = nullptr;
    SensorManager* _sensorManager = nullptr;
    ControlManager* _controlManager = nullptr;
    AquaGraph* _aquaGraph = nullptr;
    JoystickControlManager* _joystickControlManager = nullptr;
    MarineDatabase* _marineDatabase = nullptr;
    QString _programName ;
};

#endif // DNQMLGLOBAL_H
