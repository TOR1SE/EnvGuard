#include "net/devicemanager.h"

#include "core/protocol.h"

#include <QDateTime>
#include <QDebug>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cmath>
#include <utility>

namespace {

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

bool readNumber(const QJsonObject &o, const QString &key, double *out)
{
    const QJsonValue v = o.value(key);
    if (!v.isDouble())
        return false;
    const double d = v.toDouble();
    if (!std::isfinite(d))
        return false;
    *out = d;
    return true;
}

} // namespace

DeviceManager::DeviceManager(QObject *parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &DeviceManager::onNewConnection);

    m_watchdog = new QTimer(this);
    m_watchdog->setInterval(1000);
    connect(m_watchdog, &QTimer::timeout, this, &DeviceManager::onWatchdog);
}

DeviceManager::~DeviceManager()
{
    stop();
}

bool DeviceManager::start(quint16 port, QString *error)
{
    if (m_server->isListening())
        m_server->close();
    if (!m_server->listen(QHostAddress::Any, port)) {
        if (error)
            *error = m_server->errorString();
        return false;
    }
    m_watchdog->start();
    return true;
}

void DeviceManager::stop()
{
    if (m_watchdog)
        m_watchdog->stop();
    if (m_server && m_server->isListening())
        m_server->close();
    const auto conns = m_conns;
    m_conns.clear();
    for (Connection *conn : conns) {
        if (conn->socket) {
            conn->socket->disconnect(this);
            conn->socket->abort();
        }
        delete conn;
    }
    m_deviceSockets.clear();
}

quint16 DeviceManager::port() const
{
    return m_server->serverPort();
}

bool DeviceManager::deviceInfo(const QString &deviceId, DeviceInfo *out) const
{
    auto it = m_devices.constFind(deviceId);
    if (it == m_devices.constEnd())
        return false;
    if (out)
        *out = it.value();
    return true;
}

QString DeviceManager::roomOf(const QString &deviceId) const
{
    return m_devices.value(deviceId).room;
}

QString DeviceManager::deviceIdOfRoom(const QString &room) const
{
    for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it) {
        if (it.value().room == room)
            return it.key();
    }
    return QString();
}

int DeviceManager::onlineCount() const
{
    int n = 0;
    for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it) {
        if (it.value().online)
            ++n;
    }
    return n;
}

DeviceManager::Connection *DeviceManager::connectionOfDevice(const QString &deviceId) const
{
    QTcpSocket *sock = m_deviceSockets.value(deviceId, nullptr);
    if (!sock)
        return nullptr;
    return m_conns.value(sock, nullptr);
}

void DeviceManager::logFrame(const QString &direction, const QString &deviceId, const QString &room,
                             const QString &type, const QString &summary, const QString &raw, bool error)
{
    LogFrame f;
    f.timeMs = nowMs();
    f.direction = direction;
    f.deviceId = deviceId;
    f.room = room;
    f.type = type;
    f.summary = summary;
    f.raw = raw;
    f.error = error;
    emit frameLogged(f);
}

void DeviceManager::sendToSocket(Connection *conn, const QString &json)
{
    if (!conn || !conn->socket || conn->socket->state() != QAbstractSocket::ConnectedState)
        return;
    conn->socket->write(json.toUtf8());
    conn->socket->write("\n");
    conn->socket->flush();
}

void DeviceManager::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *sock = m_server->nextPendingConnection();
        auto *conn = new Connection;
        conn->socket = sock;
        conn->createdMs = nowMs();
        m_conns.insert(sock, conn);
        connect(sock, &QTcpSocket::readyRead, this, &DeviceManager::onReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &DeviceManager::onDisconnected);
        connect(sock, &QTcpSocket::errorOccurred, this, &DeviceManager::onSocketError);
    }
}

void DeviceManager::onSocketError()
{
    // 具体断线处理在 onDisconnected 中完成；这里仅记录非正常关闭的错误文本
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock)
        return;
    if (sock->error() != QAbstractSocket::RemoteHostClosedError && m_conns.contains(sock)) {
        Connection *conn = m_conns.value(sock);
        logFrame(QStringLiteral("sys"), conn->deviceId.isEmpty() ? QStringLiteral("-") : conn->deviceId,
                 roomOf(conn->deviceId), QStringLiteral("error"),
                 QStringLiteral("网络套接字异常：%1").arg(sock->errorString()), QString(), true);
    }
}

void DeviceManager::onReadyRead()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    Connection *conn = m_conns.value(sock, nullptr);
    if (!conn)
        return;
    conn->buffer.append(sock->readAll());

    int idx;
    while ((idx = conn->buffer.indexOf('\n')) >= 0) {
        QByteArray raw = conn->buffer.left(idx);
        conn->buffer.remove(0, idx + 1);
        if (raw.endsWith('\r'))
            raw.chop(1);
        if (!raw.trimmed().isEmpty())
            handleLine(conn, raw);
        if (!m_conns.contains(sock))
            return; // 处理过程中连接已被清理
    }
    // 单行超长保护：防止异常连接无限堆积内存
    if (conn->buffer.size() > Protocol::kMaxLineBytes) {
        QJsonObject dummy;
        rejectFrame(conn, QStringLiteral("单条报文超过 %1 字节上限，连接已断开").arg(Protocol::kMaxLineBytes), dummy,
                    QString::fromUtf8(conn->buffer.left(120)));
        conn->buffer.clear();
        if (conn->socket)
            conn->socket->disconnectFromHost();
    }
}

void DeviceManager::handleLine(Connection *conn, const QByteArray &rawLine)
{
    const QString raw = QString::fromUtf8(rawLine).trimmed();
    QJsonObject obj;
    QString err;
    if (!Protocol::parseLine(raw, &obj, &err)) {
        rejectFrame(conn, QStringLiteral("报文解析失败：%1").arg(err), obj, raw);
        return;
    }
    const QString type = obj.value(QStringLiteral("type")).toString();
    const QString deviceId = obj.value(QStringLiteral("device_id")).toString();

    if (type == QLatin1String("hello")) {
        handleHello(conn, obj, raw);
        return;
    }

    // 非 hello 报文必须先完成注册，且 device_id 必须与连接绑定的一致
    if (conn->deviceId.isEmpty()) {
        rejectFrame(conn, QStringLiteral("设备未注册（未发送 hello），报文已拒绝"), obj, raw);
        return;
    }
    if (conn->deviceId != deviceId) {
        rejectFrame(conn, QStringLiteral("device_id 与连接绑定的设备（%1）不一致").arg(conn->deviceId), obj, raw);
        return;
    }

    if (type == QLatin1String("telemetry")) {
        handleTelemetry(conn, obj, raw);
    } else if (type == QLatin1String("heartbeat")) {
        handleHeartbeat(conn, obj, raw);
    } else if (type == QLatin1String("ack")) {
        handleAck(conn, obj, raw);
    } else if (type == QLatin1String("error")) {
        logFrame(QStringLiteral("up"), deviceId, roomOf(deviceId), QStringLiteral("error"),
                 Protocol::summarizeFrame(obj), raw, true);
        emit notice(QStringLiteral("%1 设备上报错误：%2")
                        .arg(roomOf(deviceId), obj.value(QStringLiteral("message")).toString()),
                    true);
    } else {
        rejectFrame(conn, QStringLiteral("未知报文类型：%1").arg(type), obj, raw);
    }
}

void DeviceManager::rejectFrame(Connection *conn, const QString &reason, const QJsonObject &obj, const QString &raw)
{
    const QString type = obj.value(QStringLiteral("type")).toString();
    const QString deviceId = conn->deviceId.isEmpty()
                                 ? obj.value(QStringLiteral("device_id")).toString()
                                 : conn->deviceId;
    const QString room = roomOf(deviceId);
    logFrame(QStringLiteral("up"), deviceId.isEmpty() ? QStringLiteral("-") : deviceId, room, QStringLiteral("error"),
             reason, raw.isEmpty() ? QStringLiteral("（%1）").arg(type) : raw, true);
    emit notice(QStringLiteral("协议错误：%1").arg(reason), true);

    if (conn->socket && conn->socket->state() == QAbstractSocket::ConnectedState) {
        const QString err = Protocol::buildError(deviceId.isEmpty() ? QStringLiteral("unknown") : deviceId,
                                                 QStringLiteral("BAD_MESSAGE"), reason);
        sendToSocket(conn, err);
    }
    ++conn->badFrames;
    if (conn->badFrames >= 5) {
        logFrame(QStringLiteral("sys"), deviceId.isEmpty() ? QStringLiteral("-") : deviceId, room,
                 QStringLiteral("error"), QStringLiteral("异常报文累计 5 条，服务端断开该连接"), QString(), true);
        if (conn->socket)
            conn->socket->disconnectFromHost();
    }
}

void DeviceManager::handleHello(Connection *conn, const QJsonObject &obj, const QString &raw)
{
    const QString deviceId = obj.value(QStringLiteral("device_id")).toString().trimmed();
    const QString room = obj.value(QStringLiteral("room")).toString().trimmed();
    if (room.isEmpty()) {
        rejectFrame(conn, QStringLiteral("hello 缺少 room 字段"), obj, raw);
        return;
    }
    if (!conn->deviceId.isEmpty() && conn->deviceId != deviceId) {
        rejectFrame(conn, QStringLiteral("连接已注册为 %1，不能改注册为 %2").arg(conn->deviceId, deviceId), obj, raw);
        return;
    }

    const qint64 now = nowMs();
    // 同一设备重新连接：旧连接让位
    QTcpSocket *oldSock = m_deviceSockets.value(deviceId, nullptr);
    if (oldSock && oldSock != conn->socket) {
        Connection *oldConn = m_conns.value(oldSock, nullptr);
        if (oldConn) {
            logFrame(QStringLiteral("sys"), deviceId, room, QStringLiteral("offline"),
                     QStringLiteral("设备在新连接重新注册，旧连接已关闭"), QString(), false);
            oldConn->deviceId.clear();
        }
        m_deviceSockets.remove(deviceId);
        oldSock->disconnectFromHost();
    }

    conn->deviceId = deviceId;
    conn->badFrames = 0;
    m_deviceSockets.insert(deviceId, conn->socket);
    m_lastSeq.remove(deviceId); // 新连接序号从头发送

    auto it = m_devices.find(deviceId);
    const bool wasOnline = it != m_devices.end() && it.value().online;
    DeviceInfo info = it != m_devices.end() ? it.value() : DeviceInfo();
    info.deviceId = deviceId;
    info.room = room;
    info.model = obj.value(QStringLiteral("model")).toString(QStringLiteral("未知型号"));
    info.firmware = obj.value(QStringLiteral("fw")).toString(QStringLiteral("-"));
    info.online = true;
    info.lastSeenMs = now;
    info.registeredMs = now;
    m_devices.insert(deviceId, info);

    logFrame(QStringLiteral("up"), deviceId, room, QStringLiteral("hello"), Protocol::summarizeFrame(obj), raw, false);
    if (!wasOnline) {
        emit deviceOnlineChanged(deviceId, true, QStringLiteral("设备注册上线"));
        emit notice(QStringLiteral("设备已上线：%1（%2）").arg(room, info.model), false);
    }
    emit deviceUpdated(deviceId);
}

void DeviceManager::handleTelemetry(Connection *conn, const QJsonObject &obj, const QString &raw)
{
    const QString deviceId = conn->deviceId;
    const QString room = roomOf(deviceId);
    const qint64 now = nowMs();

    const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
    if (data.isEmpty()) {
        rejectFrame(conn, QStringLiteral("telemetry 缺少 data 对象"), obj, raw);
        return;
    }
    double temp = 0, hum = 0, light = 0, co2 = 0;
    if (!readNumber(data, QStringLiteral("temperature"), &temp)) {
        rejectFrame(conn, QStringLiteral("遥测字段 temperature 缺失或不是数字"), obj, raw);
        return;
    }
    if (!readNumber(data, QStringLiteral("humidity"), &hum)) {
        rejectFrame(conn, QStringLiteral("遥测字段 humidity 缺失或不是数字"), obj, raw);
        return;
    }
    if (!readNumber(data, QStringLiteral("light"), &light)) {
        rejectFrame(conn, QStringLiteral("遥测字段 light 缺失或不是数字"), obj, raw);
        return;
    }
    if (!readNumber(data, QStringLiteral("co2"), &co2)) {
        rejectFrame(conn, QStringLiteral("遥测字段 co2 缺失或不是数字"), obj, raw);
        return;
    }
    if (temp < -30.0 || temp > 90.0) {
        rejectFrame(conn, QStringLiteral("遥测字段 temperature=%1 超出合理范围 [-30, 90]").arg(temp, 0, 'f', 1), obj,
                    raw);
        return;
    }
    if (hum < 0.0 || hum > 100.0) {
        rejectFrame(conn, QStringLiteral("遥测字段 humidity=%1 超出合理范围 [0, 100]").arg(hum, 0, 'f', 1), obj, raw);
        return;
    }
    if (light < 0.0 || light > 200000.0) {
        rejectFrame(conn, QStringLiteral("遥测字段 light=%1 超出合理范围 [0, 200000]").arg(light, 0, 'f', 0), obj, raw);
        return;
    }
    if (co2 < 0.0 || co2 > 10000.0) {
        rejectFrame(conn, QStringLiteral("遥测字段 co2=%1 超出合理范围 [0, 10000]").arg(co2, 0, 'f', 0), obj, raw);
        return;
    }
    // 字段合法性通过后，再校验报文序号（整型且 > 0）
    const QJsonValue seqVal = obj.value(QStringLiteral("seq"));
    int seq = 0;
    if (!seqVal.isDouble()) {
        rejectFrame(conn, QStringLiteral("telemetry 缺少整数字段 seq"), obj, raw);
        return;
    }
    seq = seqVal.toInt();
    const double seqRaw = seqVal.toDouble();
    if (seq <= 0 || double(seq) != seqRaw) {
        rejectFrame(conn, QStringLiteral("telemetry 字段 seq=%1 非法").arg(seqRaw), obj, raw);
        return;
    }
    if (m_lastSeq.value(deviceId, 0) >= seq) {
        logFrame(QStringLiteral("up"), deviceId, room, QStringLiteral("telemetry"),
                 QStringLiteral("重复报文 seq=%1（<= 已接收序号 %2），已忽略").arg(seq).arg(m_lastSeq.value(deviceId)),
                 raw, true);
        qWarning().noquote() << QStringLiteral("[协议] %1 重复遥测 seq=%2（<= 已接收序号 %3），已忽略")
                                    .arg(room).arg(seq).arg(m_lastSeq.value(deviceId));
        emit notice(QStringLiteral("%1 收到重复遥测 seq=%2，已忽略").arg(room).arg(seq), false);
        return;
    }
    m_lastSeq.insert(deviceId, seq);

    auto it = m_devices.find(deviceId);
    if (it == m_devices.end())
        return;
    DeviceInfo &info = it.value();
    TelemetrySample sample;
    sample.deviceId = deviceId;
    sample.room = info.room;
    sample.seq = seq;
    sample.ts = qint64(obj.value(QStringLiteral("ts")).toDouble());
    sample.temperature = temp;
    sample.humidity = hum;
    sample.light = light;
    sample.co2 = co2;
    sample.receivedMs = now;
    if (obj.value(QStringLiteral("actuators")).isObject())
        sample.actuators = Protocol::actuatorsFromJson(obj.value(QStringLiteral("actuators")).toObject());
    else if (info.hasTelemetry)
        sample.actuators = info.latest.actuators;

    const bool wasOnline = info.online;
    info.online = true;
    info.hasTelemetry = true;
    info.lastSeenMs = now;
    info.latest = sample;

    logFrame(QStringLiteral("up"), deviceId, info.room, QStringLiteral("telemetry"), Protocol::summarizeFrame(obj),
             raw, false);
    if (!wasOnline) {
        emit deviceOnlineChanged(deviceId, true, QStringLiteral("收到遥测恢复在线"));
        emit notice(QStringLiteral("设备恢复在线：%1").arg(info.room), false);
    }
    emit telemetryReceived(sample);
    emit deviceUpdated(deviceId);
}

void DeviceManager::handleHeartbeat(Connection *conn, const QJsonObject &obj, const QString &raw)
{
    const QString deviceId = conn->deviceId;
    const qint64 now = nowMs();
    const double seqRaw = obj.value(QStringLiteral("seq")).toDouble();
    const int seq = int(seqRaw);
    if (seq <= 0 || double(seq) != seqRaw) {
        rejectFrame(conn, QStringLiteral("heartbeat 缺少合法的 seq 字段"), obj, raw);
        return;
    }
    if (m_lastSeq.value(deviceId, 0) >= seq) {
        logFrame(QStringLiteral("up"), deviceId, roomOf(deviceId), QStringLiteral("heartbeat"),
                 QStringLiteral("重复心跳 seq=%1，已忽略").arg(seq), raw, true);
        qWarning().noquote() << QStringLiteral("[协议] %1 重复心跳 seq=%2，已忽略").arg(roomOf(deviceId)).arg(seq);
        return;
    }
    m_lastSeq.insert(deviceId, seq);

    auto it = m_devices.find(deviceId);
    if (it == m_devices.end())
        return;
    const bool wasOnline = it.value().online;
    it.value().online = true;
    it.value().lastSeenMs = now;
    logFrame(QStringLiteral("up"), deviceId, it.value().room, QStringLiteral("heartbeat"), Protocol::summarizeFrame(obj), raw,
             false);
    if (!wasOnline)
        emit deviceOnlineChanged(deviceId, true, QStringLiteral("收到心跳恢复在线"));
    emit deviceUpdated(deviceId);
}

void DeviceManager::handleAck(Connection *conn, const QJsonObject &obj, const QString &raw)
{
    const QString deviceId = conn->deviceId;
    const QString room = roomOf(deviceId);
    const qint64 now = nowMs();
    const double refRaw = obj.value(QStringLiteral("ref_seq")).toDouble();
    const int refSeq = int(refRaw);
    const QString status = obj.value(QStringLiteral("status")).toString();
    const QString code = obj.value(QStringLiteral("code")).toString();
    const QString message = obj.value(QStringLiteral("message")).toString();
    const bool ok = status == QLatin1String("ok");
    const bool validStatus = ok || status == QLatin1String("error");

    // 任何合法到达的报文都刷新活跃时间
    if (auto it = m_devices.find(deviceId); it != m_devices.end()) {
        const bool wasOnline = it.value().online;
        it.value().online = true;
        it.value().lastSeenMs = now;
        if (!wasOnline) {
            emit deviceOnlineChanged(deviceId, true, QStringLiteral("收到应答恢复在线"));
            emit deviceUpdated(deviceId);
        }
    }

    if (!m_pending.contains(refSeq)) {
        logFrame(QStringLiteral("up"), deviceId, room, QStringLiteral("ack"),
                 QStringLiteral("未匹配到待应答指令 ref_seq=%1（可能已超时或重复应答），已忽略").arg(refSeq), raw, true);
        emit notice(QStringLiteral("%1 收到无法匹配的应答 ref_seq=%2，已忽略").arg(room).arg(refSeq), true);
        return;
    }
    if (!validStatus) {
        logFrame(QStringLiteral("up"), deviceId, room, QStringLiteral("ack"),
                 QStringLiteral("应答状态字段非法：status=%1").arg(status), raw, true);
        finishPending(refSeq, QStringLiteral("failed"), QStringLiteral("设备应答状态非法：%1").arg(status),
                      QStringLiteral("BAD_ACK"), false, ActuatorState());
        return;
    }

    bool hasState = false;
    ActuatorState state;
    if (obj.value(QStringLiteral("state")).isObject()) {
        state = Protocol::actuatorsFromJson(obj.value(QStringLiteral("state")).toObject());
        hasState = true;
    }
    logFrame(QStringLiteral("up"), deviceId, room, QStringLiteral("ack"), Protocol::summarizeFrame(obj), raw, !ok);
    finishPending(refSeq, ok ? QStringLiteral("ok") : QStringLiteral("failed"), message, code, hasState, state);
}

void DeviceManager::finishPending(int seq, const QString &status, const QString &message, const QString &errorCode,
                                  bool hasState, const ActuatorState &state)
{
    if (!m_pending.contains(seq))
        return;
    PendingCommand p = m_pending.take(seq);
    if (p.timer) {
        p.timer->stop();
        p.timer->deleteLater();
    }
    const qint64 now = nowMs();

    CommandResult r;
    r.ts = p.sentMs;
    r.deviceId = p.deviceId;
    r.room = p.room;
    r.cmd = p.cmd;
    r.params = p.params;
    r.source = p.source;
    r.reason = p.reason;
    r.status = status;
    if (status == QLatin1String("ok")) {
        r.ackedTs = now;
        r.latencyMs = int(now - p.sentMs);
        r.message = message.isEmpty() ? QStringLiteral("执行成功") : message;
    } else if (status == QLatin1String("failed")) {
        r.ackedTs = now;
        r.latencyMs = int(now - p.sentMs);
        const QString code = errorCode.isEmpty() ? QStringLiteral("ERROR") : errorCode;
        r.message = QStringLiteral("%1 [%2]").arg(message.isEmpty() ? QStringLiteral("设备拒绝执行") : message, code);
    } else { // timeout
        r.ackedTs = 0;
        r.latencyMs = -1;
        r.message = message;
    }

    if (hasState && r.status == QLatin1String("ok")) {
        auto it = m_devices.find(p.deviceId);
        if (it != m_devices.end()) {
            it.value().latest.actuators = state;
            emit deviceUpdated(p.deviceId);
        }
    }
    emit commandFinished(r);
}

void DeviceManager::onPendingTimeout(int seq)
{
    if (!m_pending.contains(seq))
        return;
    const PendingCommand p = m_pending.value(seq);
    const QString msg = QStringLiteral("设备未在 %1 ms 内应答（seq=%2）").arg(Protocol::kCommandTimeoutMs).arg(seq);
    logFrame(QStringLiteral("sys"), p.deviceId, p.room, QStringLiteral("timeout"),
             QStringLiteral("指令应答超时：%1 seq=%2，超过 %3 ms 未收到应答")
                 .arg(p.cmd).arg(seq).arg(Protocol::kCommandTimeoutMs),
             QString(), true);
    emit notice(QStringLiteral("%1 指令超时：%2").arg(p.room, p.cmd), true);
    finishPending(seq, QStringLiteral("timeout"), msg, QString(), false, ActuatorState());
}

void DeviceManager::failPendingForDevice(const QString &deviceId, const QString &message, bool logTimeout)
{
    Q_UNUSED(logTimeout);
    QList<int> seqs;
    for (auto it = m_pending.constBegin(); it != m_pending.constEnd(); ++it) {
        if (it.value().deviceId == deviceId)
            seqs.append(it.key());
    }
    for (int seq : seqs) {
        if (!m_pending.contains(seq))
            continue;
        const PendingCommand p = m_pending.value(seq);
        logFrame(QStringLiteral("sys"), p.deviceId, p.room, QStringLiteral("error"),
                 QStringLiteral("指令未完成：%1 seq=%2 %3").arg(p.cmd).arg(seq).arg(message), QString(), true);
        finishPending(seq, QStringLiteral("failed"), message, QStringLiteral("DEVICE_OFFLINE"), false, ActuatorState());
    }
}

void DeviceManager::sendCommand(const QString &deviceId, const QString &cmd, const QJsonObject &params,
                                const QString &source, const QString &reason)
{
    const qint64 now = nowMs();
    CommandResult r;
    r.ts = now;
    r.deviceId = deviceId;
    r.cmd = cmd;
    r.params = params;
    r.source = source;
    r.reason = reason;
    r.status = QStringLiteral("failed");

    auto it = m_devices.find(deviceId);
    if (it == m_devices.end()) {
        r.room = QStringLiteral("-");
        r.message = QStringLiteral("未知设备：%1").arg(deviceId);
        logFrame(QStringLiteral("sys"), deviceId, r.room, QStringLiteral("error"), r.message, QString(), true);
        emit notice(r.message, true);
        emit commandFinished(r);
        return;
    }
    r.room = it.value().room;

    Connection *conn = connectionOfDevice(deviceId);
    if (!it.value().online || !conn || !conn->socket || conn->socket->state() != QAbstractSocket::ConnectedState) {
        r.message = QStringLiteral("设备离线，指令未发送");
        logFrame(QStringLiteral("down"), deviceId, r.room, QStringLiteral("command"),
                 QStringLiteral("%1 %2（设备离线，未发送）").arg(cmd, Protocol::compactJson(params)), QString(), true);
        logFrame(QStringLiteral("sys"), deviceId, r.room, QStringLiteral("error"),
                 QStringLiteral("%1 指令下发失败：%2").arg(r.room, r.message), QString(), true);
        emit commandFinished(r);
        return;
    }

    const int seq = ++m_cmdSeq;
    const QString json = Protocol::buildCommand(deviceId, seq, cmd, params);
    logFrame(QStringLiteral("down"), deviceId, r.room, QStringLiteral("command"),
             QStringLiteral("seq=%1 %2 %3").arg(seq).arg(cmd, Protocol::compactJson(params)), json, false);
    sendToSocket(conn, json);

    PendingCommand p;
    p.seq = seq;
    p.deviceId = deviceId;
    p.room = it.value().room;
    p.cmd = cmd;
    p.params = params;
    p.source = source;
    p.reason = reason;
    p.sentMs = now;
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, seq]() { onPendingTimeout(seq); });
    timer->start(Protocol::kCommandTimeoutMs);
    p.timer = timer;
    m_pending.insert(seq, p);
}

void DeviceManager::onDisconnected()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    Connection *conn = m_conns.take(sock);
    if (!conn)
        return;
    const QString dev = conn->deviceId;
    if (!dev.isEmpty() && m_deviceSockets.value(dev) == sock) {
        m_deviceSockets.remove(dev);
        auto it = m_devices.find(dev);
        if (it != m_devices.end() && it.value().online) {
            it.value().online = false;
            logFrame(QStringLiteral("sys"), dev, it.value().room, QStringLiteral("offline"),
                     QStringLiteral("设备连接断开，判定离线"), QString(), true);
            emit deviceOnlineChanged(dev, false, QStringLiteral("连接断开"));
            emit deviceUpdated(dev);
        }
        failPendingForDevice(dev, QStringLiteral("设备连接断开，指令未收到应答"), false);
    }
    sock->deleteLater();
    delete conn;
}

void DeviceManager::onWatchdog()
{
    const qint64 now = nowMs();
    // 1) 未完成注册的连接：10 秒内没有 hello 则断开
    QList<Connection *> stale;
    for (Connection *conn : std::as_const(m_conns)) {
        if (conn->deviceId.isEmpty() && now - conn->createdMs > 10000)
            stale.append(conn);
    }
    for (Connection *conn : stale) {
        logFrame(QStringLiteral("sys"), QStringLiteral("-"), QString(), QStringLiteral("error"),
                 QStringLiteral("连接后 10 秒内未发送 hello，服务端主动断开"), QString(), true);
        if (conn->socket)
            conn->socket->disconnectFromHost();
    }

    // 2) 在线设备心跳/上报超时
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        if (!it.value().online || it.value().lastSeenMs <= 0)
            continue;
        if (now - it.value().lastSeenMs > Protocol::kOfflineTimeoutMs) {
            it.value().online = false;
            const QString dev = it.key();
            const QString room = it.value().room;
            logFrame(QStringLiteral("sys"), dev, room, QStringLiteral("offline"),
                     QStringLiteral("超过 %1 ms 未收到任何报文，心跳超时判定离线").arg(Protocol::kOfflineTimeoutMs),
                     QString(), true);
            emit deviceOnlineChanged(dev, false, QStringLiteral("心跳超时"));
            emit deviceUpdated(dev);
        }
    }
}
