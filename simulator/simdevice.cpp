#include "simdevice.h"

#include "core/protocol.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QtMath>

namespace {

QString stamp()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
}

double clampd(double v, double lo, double hi)
{
    return qBound(lo, v, hi);
}

// 约 [-1, +1] 的随机扰动
double noise(double amplitude)
{
    const double r = (QRandomGenerator::global()->generateDouble() * 2.0) - 1.0;
    return r * amplitude;
}

} // namespace

SimDevice::SimDevice(const Profile &profile, const QString &host, quint16 port, int periodMs, int heartbeatMs,
                     bool scenarioEnabled, QObject *parent)
    : QObject(parent)
    , m_profile(profile)
    , m_host(host)
    , m_port(port)
    , m_periodMs(periodMs)
    , m_heartbeatMs(heartbeatMs)
    , m_scenarioEnabled(scenarioEnabled)
{
    m_temp = m_profile.initTemp;
    m_hum = m_profile.initHum;
    m_lux = m_profile.initLux;
    m_co2 = m_profile.initCo2;
    m_clock.start();

    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connect(m_socket, &QTcpSocket::connected, this, &SimDevice::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &SimDevice::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &SimDevice::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &SimDevice::onSocketError);

    m_telemetryTimer = new QTimer(this);
    m_telemetryTimer->setInterval(m_periodMs);
    connect(m_telemetryTimer, &QTimer::timeout, this, &SimDevice::sendTelemetry);

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(m_heartbeatMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &SimDevice::sendHeartbeat);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(1500);
    connect(m_reconnectTimer, &QTimer::timeout, this, &SimDevice::tryReconnect);
}

void SimDevice::log(const QString &message)
{
    emit logLine(QStringLiteral("[%1] [%2|%3] %4").arg(stamp(), m_profile.room, m_profile.deviceId, message));
}

double SimDevice::elapsedSec() const
{
    return double(m_clock.elapsed()) / 1000.0;
}

void SimDevice::start()
{
    tryReconnect();
}

void SimDevice::tryReconnect()
{
    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        return;
    m_reconnectPending = false;
    log(QStringLiteral("正在连接网关 %1:%2 ...").arg(m_host).arg(m_port));
    m_socket->connectToHost(m_host, m_port);
}

void SimDevice::onConnected()
{
    m_buffer.clear();
    m_seq = 0;
    const QString hello = Protocol::buildHello(m_profile.deviceId, m_profile.room, m_profile.model,
                                               QStringLiteral("1.0.0-sim"));
    sendRaw(hello);
    log(QStringLiteral("已连接网关，发送 hello 完成设备注册"));
    m_telemetryTimer->start();
    m_heartbeatTimer->start();
    // 连接建立后尽快上报第一条遥测
    QTimer::singleShot(150, this, &SimDevice::sendTelemetry);
}

void SimDevice::onDisconnected()
{
    m_telemetryTimer->stop();
    m_heartbeatTimer->stop();
    log(QStringLiteral("与网关的连接已断开，1.5 秒后自动重连"));
    if (!m_reconnectPending) {
        m_reconnectPending = true;
        m_reconnectTimer->start();
    }
}

void SimDevice::onSocketError()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        return;
    if (!m_reconnectPending) {
        m_reconnectPending = true;
        if (!m_telemetryTimer->isActive())
            log(QStringLiteral("连接失败（%1），1.5 秒后重试").arg(m_socket->errorString()));
        m_reconnectTimer->start();
    }
}

void SimDevice::sendRaw(const QString &json)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(json.toUtf8());
    m_socket->write("\n");
    m_socket->flush();
}

void SimDevice::onReadyRead()
{
    m_buffer.append(m_socket->readAll());
    if (m_buffer.size() > Protocol::kMaxLineBytes * 4) {
        log(QStringLiteral("接收缓存异常增大，清空缓存"));
        m_buffer.clear();
        return;
    }
    int idx;
    while ((idx = m_buffer.indexOf('\n')) >= 0) {
        QByteArray raw = m_buffer.left(idx);
        m_buffer.remove(0, idx + 1);
        if (raw.endsWith('\r'))
            raw.chop(1);
        const QString line = QString::fromUtf8(raw).trimmed();
        if (!line.isEmpty())
            handleLine(line);
    }
}

void SimDevice::handleLine(const QString &line)
{
    QJsonObject obj;
    QString err;
    if (!Protocol::parseLine(line, &obj, &err)) {
        log(QStringLiteral("收到无法解析的报文：%1").arg(err));
        return;
    }
    const QString deviceId = obj.value(QStringLiteral("device_id")).toString();
    if (deviceId != m_profile.deviceId) {
        log(QStringLiteral("忽略发往其它设备的报文（device_id=%1）").arg(deviceId));
        return;
    }
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("command"))
        handleCommand(obj);
    else if (type == QLatin1String("error"))
        log(QStringLiteral("网关返回错误：[%1] %2")
                .arg(obj.value(QStringLiteral("code")).toString(), obj.value(QStringLiteral("message")).toString()));
    else
        log(QStringLiteral("收到未处理报文类型 %1").arg(type));
}

void SimDevice::handleCommand(const QJsonObject &obj)
{
    const QString cmd = obj.value(QStringLiteral("cmd")).toString();
    const int refSeq = obj.value(QStringLiteral("seq")).toInt();
    const QJsonObject params = obj.value(QStringLiteral("params")).toObject();

    // 先用副本校验参数，真正的状态修改延迟到“执行完成”时基于最新状态应用
    ActuatorState probe = m_act;
    QString code, message;
    const bool ok = Protocol::applyCommand(obj, probe, &code, &message);

    log(QStringLiteral("← 收到命令 seq=%1 %2 %3 → %4")
            .arg(refSeq)
            .arg(cmd, Protocol::compactJson(params), ok ? QStringLiteral("参数校验通过") : QStringLiteral("参数非法")));

    // 模拟执行器响应耗时 70~110ms
    const int delay = ok ? (70 + int(QRandomGenerator::global()->bounded(40))) : 40;
    QTimer::singleShot(delay, this, [this, ok, obj, cmd, refSeq]() {
        if (m_socket->state() != QAbstractSocket::ConnectedState)
            return;
        QString c, m;
        if (ok) {
            // 基于当前最新执行器状态重新应用，避免并发命令互相覆盖
            const bool applied = Protocol::applyCommand(obj, m_act, &c, &m);
            Q_UNUSED(applied);
        } else {
            Protocol::applyCommand(obj, m_act, &c, &m); // 再次取得错误信息（不会修改状态）
        }
        ++m_seq;
        const QString ack = Protocol::buildAck(m_profile.deviceId, m_seq, refSeq, cmd, ok, c, m, m_act);
        sendRaw(ack);
        log(QStringLiteral("→ 发送应答 ref_seq=%1 %2：%3 | 当前执行器：%4")
                .arg(refSeq)
                .arg(ok ? QStringLiteral("成功") : QStringLiteral("失败"), m,
                     Protocol::actuatorSummary(m_act)));
    });
}

void SimDevice::stepPhysics()
{
    const double t = elapsedSec();
    // 环境量缓慢波动（模拟昼夜/人员活动的轻微变化）
    const double wave = qSin(t / 23.0) * 0.25;
    const double humWave = qSin(t / 31.0) * 0.8;

    // ---- 温度：向环境温度趋近，风扇按档位降温 ----
    const double targetTemp = m_profile.ambientTemp + wave;
    double dT = 0.10 * (targetTemp - m_temp) - 0.22 * double(m_act.fanLevel);
    dT += noise(0.05);
    m_temp = clampd(m_temp + dT, 8.0, 45.0);

    // ---- 湿度：向环境湿度趋近，加湿器开启时上升 ----
    const double targetHum = m_profile.ambientHum + humWave;
    double dH = 0.08 * (targetHum - m_hum) + (m_act.humidifierOn ? 0.90 : 0.0);
    dH += noise(0.12);
    m_hum = clampd(m_hum + dH, 15.0, 98.0);

    // ---- 光照：环境光缓慢变化 + 灯光补光 ----
    const double ambientLux = m_profile.baseLux + qSin(t / 17.0) * 12.0;
    const double lampLux = m_act.lightOn ? double(m_act.lightBrightness) * 4.5 : 0.0;
    m_luxNoise += noise(6.0);
    m_luxNoise = clampd(m_luxNoise, -18.0, 18.0);
    m_lux = clampd(ambientLux + lampLux + m_luxNoise, 0.0, 3000.0);

    // ---- CO2：向环境本底趋近；厨房在 35~75 秒模拟烹饪，短时升高后回落 ----
    double co2Target = m_profile.ambientCo2;
    if (m_scenarioEnabled && m_profile.cookingScenario) {
        const double start = 35.0, end = 75.0, ramp = 6.0;
        if (t >= start && t <= end + ramp) {
            double w = 1.0;
            if (t < start + ramp)
                w = (t - start) / ramp;
            else if (t > end)
                w = 1.0 - (t - end) / ramp;
            co2Target += 680.0 * clampd(w, 0.0, 1.0);
        }
    }
    double dC = 0.14 * (co2Target - m_co2) + noise(7.0);
    m_co2 = clampd(m_co2 + dC, 380.0, 5000.0);
}

void SimDevice::sendTelemetry()
{
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    stepPhysics();
    ++m_seq;
    const qint64 ts = QDateTime::currentMSecsSinceEpoch();
    const QString line = Protocol::buildTelemetry(m_profile.deviceId, m_seq, ts, m_temp, m_hum, m_lux, m_co2, m_act);
    sendRaw(line);
    log(QStringLiteral("遥测 seq=%1 温度 %2℃ 湿度 %3% 光照 %4lux CO₂ %5ppm | %6")
            .arg(m_seq)
            .arg(QString::number(m_temp, 'f', 1), QString::number(m_hum, 'f', 1),
                 QString::number(qRound(m_lux)), QString::number(qRound(m_co2)), Protocol::actuatorSummary(m_act)));
}

void SimDevice::sendHeartbeat()
{
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    ++m_seq;
    sendRaw(Protocol::buildHeartbeat(m_profile.deviceId, m_seq, QDateTime::currentMSecsSinceEpoch()));
    log(QStringLiteral("心跳 seq=%1").arg(m_seq));
}
