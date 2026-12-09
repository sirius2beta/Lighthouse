#pragma once

#include <QObject>
#include <QElapsedTimer>
#include <QFile>
#include <QQueue>
#include <QTimer>

#include "MAVLinkLib.h"

class QTextStream;

class LinkHealthLogger final : public QObject
{
    Q_OBJECT
public:
    explicit LinkHealthLogger(QObject *parent = nullptr);
    ~LinkHealthLogger() override;

    void recordHeartbeatSent(bool primary);
    void recordRx(bool primary, const mavlink_message_t &message, qint64 bytes, bool active);
    void routeSwitch(const QString &from, const QString &to, qint64 switchExecUs);

private slots:
    void checkTimeouts();
    void writePeriodicStat();

private:
    struct LinkState {
        qint64 lastHeartbeatMs = -1;
        qint64 lastHeartbeatSentMs = -1;
        qint64 rttMs = -1;
        bool timeoutReported = false;
        bool haveSequence = false;
        uint8_t lastSequence = 0;
        qint64 rxBytesWindow = 0;
        QQueue<QPair<int, int>> lossWindow;
        int lossPackets = 0;
        int totalPackets = 0;
    };

    static constexpr qint64 HeartbeatTimeoutMs = 5000;
    static constexpr int LossWindowSize = 100;

    QString csv(const QString &value) const;
    QString activeChannel() const;
    QString modeFromHeartbeat(const mavlink_heartbeat_t &heartbeat) const;
    double lossPercent(const LinkState &state) const;
    qint64 ageMs(const LinkState &state) const;
    void writeRow(const QString &eventType, const QString &detail, bool flush);
    void updateSequenceLoss(LinkState &state, uint8_t sequence);

    QFile _file;
    QTextStream *_stream = nullptr;
    QElapsedTimer _mono;
    QTimer _timeoutTimer;
    QTimer _periodicTimer;
    LinkState _primary;
    LinkState _secondary;
    qint64 _lastRxMs = -1;
    qint64 _activeRxBytes = 0;
    QString _activeChannel = QStringLiteral("PRIMARY");
    bool _awaitingStreamResume = false;
    qint64 _routeSwitchMs = -1;
    QString _lastMode = QStringLiteral("UNKNOWN");
};
