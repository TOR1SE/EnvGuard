#include "core/protocol.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtMath>

namespace Protocol {

namespace {

QString num(double v, int decimals)
{
    return QString::number(v, 'f', decimals);
}

QJsonDocument doc(const QJsonObject &o)
{
    return QJsonDocument(o);
}

bool readInt(const QJsonValue &v, int *out)
{
    if (!v.isDouble())
        return false;
    const double d = v.toDouble();
    if (!qFuzzyCompare(d, qRound64(d)))
        return false;
    *out = int(qRound64(d));
    return true;
}

} // namespace

QJsonObject actuatorsToJson(const ActuatorState &a)
{
    QJsonObject fan;
    fan.insert(QStringLiteral("on"), a.fanLevel > 0);
    fan.insert(QStringLiteral("level"), a.fanLevel);

    QJsonObject light;
    light.insert(QStringLiteral("on"), a.lightOn);
    light.insert(QStringLiteral("brightness"), a.lightOn ? a.lightBrightness : 0);

    QJsonObject humidifier;
    humidifier.insert(QStringLiteral("on"), a.humidifierOn);

    QJsonObject o;
    o.insert(QStringLiteral("fan"), fan);
    o.insert(QStringLiteral("light"), light);
    o.insert(QStringLiteral("humidifier"), humidifier);
    return o;
}

ActuatorState actuatorsFromJson(const QJsonObject &o)
{
    ActuatorState a;
    const QJsonObject fan = o.value(QStringLiteral("fan")).toObject();
    a.fanLevel = qBound(0, fan.value(QStringLiteral("level")).toInt(0), 3);
    if (!fan.value(QStringLiteral("on")).toBool(a.fanLevel > 0))
        a.fanLevel = 0;

    const QJsonObject light = o.value(QStringLiteral("light")).toObject();
    a.lightOn = light.value(QStringLiteral("on")).toBool(false);
    a.lightBrightness = qBound(0, light.value(QStringLiteral("brightness")).toInt(0), 100);

    const QJsonObject humidifier = o.value(QStringLiteral("humidifier")).toObject();
    a.humidifierOn = humidifier.value(QStringLiteral("on")).toBool(false);
    return a;
}

QString buildHello(const QString &deviceId, const QString &room, const QString &model, const QString &fw)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("hello"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("room"), room);
    o.insert(QStringLiteral("model"), model);
    o.insert(QStringLiteral("fw"), fw);
    o.insert(QStringLiteral("sensors"), QJsonArray{QStringLiteral("temperature"), QStringLiteral("humidity"),
                                                   QStringLiteral("light"), QStringLiteral("co2")});
    o.insert(QStringLiteral("actuators"), QJsonArray{QStringLiteral("fan"), QStringLiteral("light"),
                                                     QStringLiteral("humidifier")});
    o.insert(QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch());
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

QString buildTelemetry(const QString &deviceId, int seq, qint64 ts, double temperature, double humidity,
                       double light, double co2, const ActuatorState &act)
{
    QJsonObject data;
    data.insert(QStringLiteral("temperature"), qRound(temperature * 10.0) / 10.0);
    data.insert(QStringLiteral("humidity"), qRound(humidity * 10.0) / 10.0);
    data.insert(QStringLiteral("light"), qRound(light));
    data.insert(QStringLiteral("co2"), qRound(co2));

    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("telemetry"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("ts"), double(ts));
    o.insert(QStringLiteral("data"), data);
    o.insert(QStringLiteral("actuators"), actuatorsToJson(act));
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

QString buildHeartbeat(const QString &deviceId, int seq, qint64 ts)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("heartbeat"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("ts"), double(ts));
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

QString buildCommand(const QString &deviceId, int seq, const QString &cmd, const QJsonObject &params)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("command"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("cmd"), cmd);
    o.insert(QStringLiteral("params"), params);
    o.insert(QStringLiteral("ts"), double(QDateTime::currentMSecsSinceEpoch()));
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

QString buildAck(const QString &deviceId, int seq, int refSeq, const QString &cmd, bool ok,
                 const QString &code, const QString &message, const ActuatorState &act)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("ack"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("seq"), seq);
    o.insert(QStringLiteral("ref_seq"), refSeq);
    o.insert(QStringLiteral("cmd"), cmd);
    o.insert(QStringLiteral("status"), ok ? QStringLiteral("ok") : QStringLiteral("error"));
    o.insert(QStringLiteral("code"), code);
    o.insert(QStringLiteral("message"), message);
    o.insert(QStringLiteral("ts"), double(QDateTime::currentMSecsSinceEpoch()));
    o.insert(QStringLiteral("state"), actuatorsToJson(act));
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

QString buildError(const QString &deviceId, const QString &code, const QString &message)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("error"));
    o.insert(QStringLiteral("device_id"), deviceId);
    o.insert(QStringLiteral("code"), code);
    o.insert(QStringLiteral("message"), message);
    return QString::fromUtf8(doc(o).toJson(QJsonDocument::Compact));
}

bool parseLine(const QString &line, QJsonObject *out, QString *error)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        if (error)
            *error = QStringLiteral("空报文");
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument d = QJsonDocument::fromJson(trimmed.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("JSON 解析失败（偏移 %1）：%2").arg(pe.offset).arg(pe.errorString());
        return false;
    }
    if (!d.isObject()) {
        if (error)
            *error = QStringLiteral("报文顶层必须是 JSON 对象");
        return false;
    }
    const QJsonObject o = d.object();
    const QString type = o.value(QStringLiteral("type")).toString();
    const QString deviceId = o.value(QStringLiteral("device_id")).toString();
    if (type.isEmpty()) {
        if (error)
            *error = QStringLiteral("缺少字段 type");
        return false;
    }
    if (deviceId.isEmpty()) {
        if (error)
            *error = QStringLiteral("缺少字段 device_id");
        return false;
    }
    if (out)
        *out = o;
    return true;
}

bool applyCommand(const QJsonObject &command, ActuatorState &act, QString *code, QString *message)
{
    const QString cmd = command.value(QStringLiteral("cmd")).toString();
    const QJsonObject params = command.value(QStringLiteral("params")).toObject();

    auto fail = [&](const QString &c, const QString &m) {
        if (code)
            *code = c;
        if (message)
            *message = m;
        return false;
    };
    auto succeed = [&](const QString &m) {
        if (code)
            code->clear();
        if (message)
            *message = m;
        return true;
    };

    if (cmd == QLatin1String("set_fan")) {
        int level = -1;
        if (!params.contains(QStringLiteral("level")) || !readInt(params.value(QStringLiteral("level")), &level)
            || level < 0 || level > 3)
            return fail(QStringLiteral("INVALID_PARAM"), QStringLiteral("风扇档位需为 0–3 的整数"));
        act.fanLevel = level;
        return succeed(level == 0 ? QStringLiteral("风扇已关闭")
                                  : QStringLiteral("风扇已设为 %1 档").arg(level));
    }

    if (cmd == QLatin1String("set_light")) {
        const QJsonValue onVal = params.value(QStringLiteral("on"));
        if (!onVal.isBool())
            return fail(QStringLiteral("INVALID_PARAM"), QStringLiteral("灯光参数 on 需为布尔值"));
        const bool on = onVal.toBool();
        if (!on) {
            act.lightOn = false;
            act.lightBrightness = 0;
            return succeed(QStringLiteral("灯光已关闭"));
        }
        int brightness = -1;
        if (!params.contains(QStringLiteral("brightness"))
            || !readInt(params.value(QStringLiteral("brightness")), &brightness)
            || brightness < 1 || brightness > 100)
            return fail(QStringLiteral("INVALID_PARAM"), QStringLiteral("亮度需为 1–100 的整数"));
        act.lightOn = true;
        act.lightBrightness = brightness;
        return succeed(QStringLiteral("灯光已开启，亮度 %1%").arg(brightness));
    }

    if (cmd == QLatin1String("set_humidifier")) {
        const QJsonValue onVal = params.value(QStringLiteral("on"));
        if (!onVal.isBool())
            return fail(QStringLiteral("INVALID_PARAM"), QStringLiteral("加湿器参数 on 需为布尔值"));
        act.humidifierOn = onVal.toBool();
        return succeed(act.humidifierOn ? QStringLiteral("加湿器已开启") : QStringLiteral("加湿器已关闭"));
    }

    if (cmd == QLatin1String("ping"))
        return succeed(QStringLiteral("pong"));

    return fail(QStringLiteral("UNKNOWN_COMMAND"), QStringLiteral("不支持的命令：%1").arg(cmd));
}

QString metricDisplayName(const QString &metric)
{
    if (metric == QLatin1String("temperature"))
        return QStringLiteral("温度");
    if (metric == QLatin1String("humidity"))
        return QStringLiteral("湿度");
    if (metric == QLatin1String("light"))
        return QStringLiteral("光照");
    if (metric == QLatin1String("co2"))
        return QStringLiteral("CO₂");
    return metric;
}

QString actuatorSummary(const ActuatorState &a)
{
    const QString fan = a.fanLevel > 0 ? QStringLiteral("风扇 %1 档").arg(a.fanLevel) : QStringLiteral("风扇 关");
    const QString light = a.lightOn ? QStringLiteral("灯光 %1%").arg(a.lightBrightness) : QStringLiteral("灯光 关");
    const QString hum = a.humidifierOn ? QStringLiteral("加湿 开") : QStringLiteral("加湿 关");
    return QStringLiteral("%1 · %2 · %3").arg(fan, light, hum);
}

QString summarizeFrame(const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("hello")) {
        return QStringLiteral("设备注册：%1 · %2 · 固件 %3")
            .arg(obj.value(QStringLiteral("room")).toString(), obj.value(QStringLiteral("model")).toString(),
                 obj.value(QStringLiteral("fw")).toString());
    }
    if (type == QLatin1String("telemetry")) {
        const QJsonObject d = obj.value(QStringLiteral("data")).toObject();
        const ActuatorState a = actuatorsFromJson(obj.value(QStringLiteral("actuators")).toObject());
        return QStringLiteral("seq=%1 | 温度 %2℃ · 湿度 %3% · 光照 %4 lux · CO₂ %5 ppm | %6")
            .arg(obj.value(QStringLiteral("seq")).toInt())
            .arg(num(d.value(QStringLiteral("temperature")).toDouble(), 1),
                 num(d.value(QStringLiteral("humidity")).toDouble(), 1),
                 num(d.value(QStringLiteral("light")).toDouble(), 0),
                 num(d.value(QStringLiteral("co2")).toDouble(), 0), actuatorSummary(a));
    }
    if (type == QLatin1String("heartbeat")) {
        return QStringLiteral("心跳 seq=%1").arg(obj.value(QStringLiteral("seq")).toInt());
    }
    if (type == QLatin1String("command")) {
        return QStringLiteral("%1 %2").arg(obj.value(QStringLiteral("cmd")).toString(),
                                          compactJson(obj.value(QStringLiteral("params")).toObject()));
    }
    if (type == QLatin1String("ack")) {
        const QString status = obj.value(QStringLiteral("status")).toString();
        const QString msg = obj.value(QStringLiteral("message")).toString();
        if (status == QLatin1String("ok"))
            return QStringLiteral("应答 ref_seq=%1：执行成功 · %2").arg(obj.value(QStringLiteral("ref_seq")).toInt()).arg(msg);
        return QStringLiteral("应答 ref_seq=%1：执行失败 [%2] %3")
            .arg(obj.value(QStringLiteral("ref_seq")).toInt())
            .arg(obj.value(QStringLiteral("code")).toString(), msg);
    }
    if (type == QLatin1String("error")) {
        return QStringLiteral("协议错误 [%1] %2")
            .arg(obj.value(QStringLiteral("code")).toString(), obj.value(QStringLiteral("message")).toString());
    }
    return compactJson(obj);
}

QString compactJson(const QJsonObject &obj)
{
    const QJsonDocument d(obj);
    return QString::fromUtf8(d.toJson(QJsonDocument::Compact));
}

bool validateThresholds(const ThresholdRow &t, QString *error)
{
    auto fail = [&](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    if (t.tempLow < 0.0 || t.tempLow > 35.0)
        return fail(QStringLiteral("温度下限需在 0–35℃ 之间"));
    if (t.tempHigh < 10.0 || t.tempHigh > 50.0)
        return fail(QStringLiteral("温度上限需在 10–50℃ 之间"));
    if (t.tempLow >= t.tempHigh - 1.0)
        return fail(QStringLiteral("温度下限需至少比上限低 1℃"));
    if (t.humLow < 5.0 || t.humLow > 90.0)
        return fail(QStringLiteral("湿度下限需在 5–90% 之间"));
    if (t.humHigh < 15.0 || t.humHigh > 100.0)
        return fail(QStringLiteral("湿度上限需在 15–100% 之间"));
    if (t.humLow >= t.humHigh - 5.0)
        return fail(QStringLiteral("湿度下限需至少比上限低 5%"));
    if (t.lightLow < 10.0 || t.lightLow > 5000.0)
        return fail(QStringLiteral("光照下限需在 10–5000 lux 之间"));
    if (t.co2High < 400.0 || t.co2High > 5000.0)
        return fail(QStringLiteral("CO₂ 上限需在 400–5000 ppm 之间"));
    return true;
}

} // namespace Protocol
