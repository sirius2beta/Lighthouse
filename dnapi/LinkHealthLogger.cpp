#include "LinkHealthLogger.h"

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>
#include <QTextStream>

LinkHealthLogger::LinkHealthLogger(QObject *parent)
    : QObject(parent)
{
    _mono.start();

    QString directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                        + QStringLiteral("/Lighthouse_logs");
    QDir().mkpath(directory);

    const QString filename = directory + QStringLiteral("/lighthouse_%1.csv")
                                 .arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
    _file.setFileName(filename);
    if (_file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append)) {
        _stream = new QTextStream(&_file);
        (*_stream) << "mono_ms,utc_iso,event_type,active_ch,pri_age_ms,sec_age_ms,pri_loss_pct,sec_loss_pct,mav_rx_kbps,pri_rtt_ms,sec_rtt_ms,detail\n";
        _stream->flush();
    }

    connect(&_timeoutTimer, &QTimer::timeout, this, &LinkHealthLogger::checkTimeouts);
    _timeoutTimer.setInterval(50);
    _timeoutTimer.start();

    connect(&_periodicTimer, &QTimer::timeout, this, &LinkHealthLogger::writePeriodicStat);
    _periodicTimer.setInterval(1000);
    _periodicTimer.start();
}

LinkHealthLogger::~LinkHealthLogger()
{
    if (_stream) {
        _stream->flush();
        delete _stream;
    }
    if (_file.isOpen()) {
        _file.flush();
        _file.close();
    }
}

qint64 LinkHealthLogger::ageMs(const LinkState &state) const
{
    return state.lastHeartbeatMs < 0 ? -1 : _mono.elapsed() - state.lastHeartbeatMs;
}

double LinkHealthLogger::lossPercent(const LinkState &state) const
{
    return state.totalPackets == 0 ? 0.0 : (100.0 * state.lossPackets / state.totalPackets);
}

QString LinkHealthLogger::activeChannel() const
{
    return _activeChannel;
}

QString LinkHealthLogger::csv(const QString &value) const
{
    QString escaped = value;
    escaped.replace('"', QStringLiteral("\"\""));
    return QStringLiteral("\"") + escaped + QStringLiteral("\"");
}

QString LinkHealthLogger::modeFromHeartbeat(const mavlink_heartbeat_t &heartbeat) const
{
    // Common ArduPilot custom_mode values. Unknown values remain explicit.
    switch (heartbeat.custom_mode) {
    case 3: return QStringLiteral("AUTO");
    case 5: return QStringLiteral("LOITER");
    case 0: return QStringLiteral("STABILIZE");
    default: return QStringLiteral("CUSTOM_%1").arg(heartbeat.custom_mode);
    }
}

void LinkHealthLogger::updateSequenceLoss(LinkState &state, uint8_t sequence)
{
    if (!state.haveSequence) {
        state.haveSequence = true;
        state.lastSequence = sequence;
        return;
    }

    const int delta = (static_cast<int>(sequence) - static_cast<int>(state.lastSequence) + 256) % 256;
    if (delta == 0) return;

    const int lost = delta > 1 ? delta - 1 : 0;
    const QPair<int, int> sample(lost, delta);
    state.lossWindow.enqueue(sample);
    state.lossPackets += lost;
    state.totalPackets += delta;
    state.lastSequence = sequence;

    while (state.lossWindow.size() > LossWindowSize) {
        const auto old = state.lossWindow.dequeue();
        state.lossPackets -= old.first;
        state.totalPackets -= old.second;
    }
}

void LinkHealthLogger::recordHeartbeatSent(bool primary)
{
    LinkState &state = primary ? _primary : _secondary;
    state.lastHeartbeatSentMs = _mono.elapsed();
}

void LinkHealthLogger::recordRx(bool primary, const mavlink_message_t &message, qint64 bytes, bool active)
{
    const qint64 now = _mono.elapsed();
    LinkState &state = primary ? _primary : _secondary;
    state.rxBytesWindow += bytes;
    if (active) _activeRxBytes += bytes;

    const bool isCustomHeartbeat = message.msgid == MAVLINK_MSG_ID_CUSTOM_LEGACY_WRAPPER;
    if (isCustomHeartbeat) {
        mavlink_custom_legacy_wrapper_t wrapper{};
        mavlink_msg_custom_legacy_wrapper_decode(&message, &wrapper);
        if (wrapper.topic == 0) {
            state.lastHeartbeatMs = now;
            state.timeoutReported = false;
            updateSequenceLoss(state, message.seq);
            if (state.lastHeartbeatSentMs >= 0) {
                state.rttMs = now - state.lastHeartbeatSentMs;
            }
        }
    } else if (message.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
        mavlink_heartbeat_t heartbeat{};
        mavlink_msg_heartbeat_decode(&message, &heartbeat);
        _lastMode = modeFromHeartbeat(heartbeat);
    }

    if (_awaitingStreamResume && !isCustomHeartbeat && active) {
        const qint64 outage = _lastRxMs < 0 ? (now - _routeSwitchMs) : (now - _lastRxMs);
        writeRow(QStringLiteral("GCS_STREAM_RESUMED"),
                 QStringLiteral("total_outage_ms=%1").arg(qMax<qint64>(0, outage)), true);
        _awaitingStreamResume = false;
    }
    _lastRxMs = now;
}

void LinkHealthLogger::routeSwitch(const QString &from, const QString &to, qint64 switchExecUs)
{
    if (from == to) return;
    _activeChannel = to;
    _routeSwitchMs = _mono.elapsed();
    _awaitingStreamResume = true;
    writeRow(QStringLiteral("ROUTE_SWITCH"),
             QStringLiteral("from=%1;to=%2;switch_exec_us=%3").arg(from, to).arg(switchExecUs), true);
}

void LinkHealthLogger::checkTimeouts()
{
    const qint64 now = _mono.elapsed();
    auto check = [&](LinkState &state, const QString &channel) {
        if (state.lastHeartbeatMs < 0) return;
        const qint64 age = now - state.lastHeartbeatMs;
        if (age > HeartbeatTimeoutMs && !state.timeoutReported) {
            state.timeoutReported = true;
            state.rttMs = -1;
            writeRow(QStringLiteral("HB_TIMEOUT"),
                     QStringLiteral("ch=%1;threshold_ms=%2").arg(channel).arg(HeartbeatTimeoutMs), true);
        }
    };
    check(_primary, QStringLiteral("PRI"));
    check(_secondary, QStringLiteral("SEC"));
}

void LinkHealthLogger::writeRow(const QString &eventType, const QString &detail, bool flush)
{
    if (!_stream) return;
    const qint64 now = _mono.elapsed();
    const double rxKbps = _activeRxBytes * 8.0 / 1000.0;
    const qint64 priAge = ageMs(_primary);
    const qint64 secAge = ageMs(_secondary);
    const qint64 priRtt = priAge > HeartbeatTimeoutMs ? -1 : _primary.rttMs;
    const qint64 secRtt = secAge > HeartbeatTimeoutMs ? -1 : _secondary.rttMs;
    (*_stream) << now << ','
               << csv(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)) << ','
               << csv(eventType) << ','
               << csv(activeChannel()) << ','
               << priAge << ',' << secAge << ','
               << QString::number(lossPercent(_primary), 'f', 2) << ','
               << QString::number(lossPercent(_secondary), 'f', 2) << ','
               << QString::number(rxKbps, 'f', 3) << ','
               << priRtt << ',' << secRtt << ','
               << csv(detail) << '\n';
    if (flush) _stream->flush();
}

void LinkHealthLogger::writePeriodicStat()
{
    writeRow(QStringLiteral("PERIODIC_STAT"),
             QStringLiteral("telem_mode=%1").arg(_lastMode), false);
    _activeRxBytes = 0;
}
