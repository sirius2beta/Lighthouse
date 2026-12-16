#include "joystickcontrolmanager.h"

#include "dncore.h"
#include "boatitem.h"
#include "networkmanager.h"

#include <QtGlobal>

JoystickControlManager::JoystickControlManager(QObject *parent, DNCore *core)
    : QObject(parent),
      _core(core)
{
    _sendTimer.setInterval(50); // 20 Hz MANUAL_CONTROL stream
    connect(&_sendTimer, &QTimer::timeout, this, &JoystickControlManager::sendManualControl);
}

void JoystickControlManager::setEnabled(bool enabled)
{
    if (_enabled == enabled) {
        return;
    }

    _enabled = enabled;
    if (_enabled) {
        _sendTimer.start();
        sendManualControl();
    } else {
        _sendTimer.stop();
        // Send one neutral command before stopping the stream.
        const int oldThrottle = _throttle;
        const int oldRudder = _rudder;
        _throttle = 0;
        _rudder = 0;
        sendManualControl();
        _throttle = oldThrottle;
        _rudder = oldRudder;
        emit axesChanged();
    }
    emit enabledChanged();
}

void JoystickControlManager::setAxes(int throttle, int rudder)
{
    const int boundedThrottle = qBound(-1000, throttle, 1000);
    const int boundedRudder = qBound(-1000, rudder, 1000);
    if (_throttle == boundedThrottle && _rudder == boundedRudder) {
        return;
    }

    _throttle = boundedThrottle;
    _rudder = boundedRudder;
    emit axesChanged();
}

void JoystickControlManager::sendManualControl()
{
    if (!_core || !_core->boatManager() || !_core->networkManager()) {
        return;
    }

    BoatItem *boat = _core->boatManager()->activeBoat();
    if (!boat) {
        return;
    }

    _core->networkManager()->sendManualControl(
        static_cast<uint8_t>(boat->ID()), _throttle, _rudder);
}
