#ifndef JOYSTICKCONTROLMANAGER_H
#define JOYSTICKCONTROLMANAGER_H

#include <QObject>
#include <QTimer>

class DNCore;

class JoystickControlManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int throttle READ throttle NOTIFY axesChanged)
    Q_PROPERTY(int rudder READ rudder NOTIFY axesChanged)

public:
    explicit JoystickControlManager(QObject *parent = nullptr, DNCore *core = nullptr);

    bool enabled() const { return _enabled; }
    int throttle() const { return _throttle; }
    int rudder() const { return _rudder; }

    Q_INVOKABLE void setEnabled(bool enabled);
    Q_INVOKABLE void setAxes(int throttle, int rudder);

signals:
    void enabledChanged();
    void axesChanged();

private slots:
    void sendManualControl();

private:
    DNCore *_core = nullptr;
    QTimer _sendTimer;
    int _throttle = 0;
    int _rudder = 0;
    bool _enabled = false;
};

#endif // JOYSTICKCONTROLMANAGER_H
