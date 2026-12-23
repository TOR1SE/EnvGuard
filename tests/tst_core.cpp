#include <QtTest>

#include "core/protocol.h"
#include "core/ruleengine.h"

namespace {

TelemetrySample makeSample(const QString &room, double temp, double hum, double light, double co2,
                           const ActuatorState &act = ActuatorState())
{
    TelemetrySample s;
    s.deviceId = QStringLiteral("env-%1-01").arg(room);
    s.room = room;
    s.ts = 1000;
    s.seq = 1;
    s.temperature = temp;
    s.humidity = hum;
    s.light = light;
    s.co2 = co2;
    s.actuators = act;
    return s;
}

ActuatorState act(int fan, bool lightOn, int brightness, bool hum)
{
    ActuatorState a;
    a.fanLevel = fan;
    a.lightOn = lightOn;
    a.lightBrightness = lightOn ? brightness : 0;
    a.humidifierOn = hum;
    return a;
}

} // namespace

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void protocolRoundTrip();
    void protocolRejectBadMessages();
    void protocolApplyCommand_data();
    void protocolApplyCommand();
    void thresholdValidation();
    void alarmRaiseHysteresisResolve();
    void alarmEscalationAndRecovery();
    void autoPolicyFan();
    void autoPolicyFanCooldown();
    void autoPolicyLight();
    void autoPolicyHumidifier();
    void autoPolicyDisabled();
};

void TestCore::protocolRoundTrip()
{
    const ActuatorState a = act(2, true, 80, false);
    const QString line = Protocol::buildTelemetry(QStringLiteral("env-living-01"), 12, 1735000000000LL, 28.36,
                                                  61.24, 420.4, 655.0, a);
    QVERIFY(!line.contains(QLatin1Char('\n')));

    QJsonObject obj;
    QString err;
    QVERIFY2(Protocol::parseLine(line, &obj, &err), qPrintable(err));
    QCOMPARE(obj.value(QStringLiteral("type")).toString(), QStringLiteral("telemetry"));
    QCOMPARE(obj.value(QStringLiteral("device_id")).toString(), QStringLiteral("env-living-01"));
    QCOMPARE(obj.value(QStringLiteral("seq")).toInt(), 12);

    const QJsonObject data = obj.value(QStringLiteral("data")).toObject();
    QCOMPARE(data.value(QStringLiteral("temperature")).toDouble(), 28.4);
    QCOMPARE(data.value(QStringLiteral("humidity")).toDouble(), 61.2);
    QCOMPARE(data.value(QStringLiteral("light")).toDouble(), 420.0);
    QCOMPARE(data.value(QStringLiteral("co2")).toDouble(), 655.0);

    const ActuatorState parsed = Protocol::actuatorsFromJson(obj.value(QStringLiteral("actuators")).toObject());
    QCOMPARE(parsed.fanLevel, 2);
    QVERIFY(parsed.lightOn);
    QCOMPARE(parsed.lightBrightness, 80);
    QVERIFY(!parsed.humidifierOn);

    // 命令与应答
    QJsonObject params;
    params.insert(QStringLiteral("level"), 3);
    const QString cmdLine = Protocol::buildCommand(QStringLiteral("env-living-01"), 7, QStringLiteral("set_fan"), params);
    QVERIFY(Protocol::parseLine(cmdLine, &obj, &err));
    QCOMPARE(obj.value(QStringLiteral("cmd")).toString(), QStringLiteral("set_fan"));
    QCOMPARE(obj.value(QStringLiteral("params")).toObject().value(QStringLiteral("level")).toInt(), 3);

    const QString ackLine = Protocol::buildAck(QStringLiteral("env-living-01"), 31, 7, QStringLiteral("set_fan"), true,
                                               QString(), QStringLiteral("风扇已设为 3 档"), act(3, false, 0, false));
    QVERIFY(Protocol::parseLine(ackLine, &obj, &err));
    QCOMPARE(obj.value(QStringLiteral("type")).toString(), QStringLiteral("ack"));
    QCOMPARE(obj.value(QStringLiteral("ref_seq")).toInt(), 7);
    QCOMPARE(obj.value(QStringLiteral("status")).toString(), QStringLiteral("ok"));

    // 摘要包含关键信息
    const QString summary = Protocol::summarizeFrame(obj);
    QVERIFY(summary.contains(QStringLiteral("ref_seq=7")));
}

void TestCore::protocolRejectBadMessages()
{
    QJsonObject obj;
    QString err;

    QVERIFY(!Protocol::parseLine(QStringLiteral("{not json"), &obj, &err));
    QVERIFY(err.contains(QStringLiteral("JSON 解析失败")));

    QVERIFY(!Protocol::parseLine(QStringLiteral("[1,2,3]"), &obj, &err));
    QVERIFY(err.contains(QStringLiteral("JSON 对象")));

    QVERIFY(!Protocol::parseLine(QStringLiteral("{\"device_id\":\"a\"}"), &obj, &err));
    QVERIFY(err.contains(QStringLiteral("type")));

    QVERIFY(!Protocol::parseLine(QStringLiteral("{\"type\":\"telemetry\"}"), &obj, &err));
    QVERIFY(err.contains(QStringLiteral("device_id")));

    QVERIFY(Protocol::parseLine(QStringLiteral(" {\"type\":\"heartbeat\",\"device_id\":\"d1\",\"seq\":1} "), &obj, &err));
}

void TestCore::protocolApplyCommand_data()
{
    QTest::addColumn<QString>("cmd");
    QTest::addColumn<QJsonObject>("params");
    QTest::addColumn<bool>("ok");
    QTest::addColumn<QString>("code");

    auto p = [](std::initializer_list<QPair<QString, QJsonValue>> kv) {
        QJsonObject o;
        for (const auto &it : kv)
            o.insert(it.first, it.second);
        return o;
    };

    QTest::newRow("fan ok") << QStringLiteral("set_fan") << p({{QStringLiteral("level"), 2}}) << true << QString();
    QTest::newRow("fan zero") << QStringLiteral("set_fan") << p({{QStringLiteral("level"), 0}}) << true << QString();
    QTest::newRow("fan too high") << QStringLiteral("set_fan") << p({{QStringLiteral("level"), 4}}) << false
                                  << QStringLiteral("INVALID_PARAM");
    QTest::newRow("fan negative") << QStringLiteral("set_fan") << p({{QStringLiteral("level"), -1}}) << false
                                  << QStringLiteral("INVALID_PARAM");
    QTest::newRow("fan float") << QStringLiteral("set_fan") << p({{QStringLiteral("level"), 1.5}}) << false
                               << QStringLiteral("INVALID_PARAM");
    QTest::newRow("fan missing") << QStringLiteral("set_fan") << QJsonObject() << false
                                 << QStringLiteral("INVALID_PARAM");
    QTest::newRow("light ok") << QStringLiteral("set_light")
                              << p({{QStringLiteral("on"), true}, {QStringLiteral("brightness"), 60}}) << true
                              << QString();
    QTest::newRow("light off ok") << QStringLiteral("set_light") << p({{QStringLiteral("on"), false}}) << true
                                  << QString();
    QTest::newRow("light bad brightness") << QStringLiteral("set_light")
                                          << p({{QStringLiteral("on"), true}, {QStringLiteral("brightness"), 0}})
                                          << false << QStringLiteral("INVALID_PARAM");
    QTest::newRow("light missing on") << QStringLiteral("set_light")
                                      << p({{QStringLiteral("brightness"), 50}}) << false
                                      << QStringLiteral("INVALID_PARAM");
    QTest::newRow("humidifier ok") << QStringLiteral("set_humidifier")
                                   << p({{QStringLiteral("on"), true}}) << true << QString();
    QTest::newRow("humidifier bad") << QStringLiteral("set_humidifier")
                                    << p({{QStringLiteral("on"), QStringLiteral("yes")}}) << false
                                    << QStringLiteral("INVALID_PARAM");
    QTest::newRow("ping") << QStringLiteral("ping") << QJsonObject() << true << QString();
    QTest::newRow("unknown") << QStringLiteral("reboot") << QJsonObject() << false
                             << QStringLiteral("UNKNOWN_COMMAND");
}

void TestCore::protocolApplyCommand()
{
    QFETCH(QString, cmd);
    QFETCH(QJsonObject, params);
    QFETCH(bool, ok);
    QFETCH(QString, code);

    QJsonObject command;
    command.insert(QStringLiteral("type"), QStringLiteral("command"));
    command.insert(QStringLiteral("device_id"), QStringLiteral("d1"));
    command.insert(QStringLiteral("seq"), 1);
    command.insert(QStringLiteral("cmd"), cmd);
    command.insert(QStringLiteral("params"), params);

    ActuatorState a = act(1, true, 50, false);
    QString c, msg;
    const bool result = Protocol::applyCommand(command, a, &c, &msg);
    QCOMPARE(result, ok);
    QCOMPARE(c, code);
    QVERIFY(!msg.isEmpty());

    // 失败的命令不能修改执行器状态
    if (!ok) {
        QCOMPARE(a.fanLevel, 1);
        QCOMPARE(a.lightBrightness, 50);
        QVERIFY(a.lightOn);
    }
}

void TestCore::thresholdValidation()
{
    ThresholdRow t;
    QString err;
    QVERIFY2(Protocol::validateThresholds(t, &err), qPrintable(err));

    t.tempHigh = t.tempLow; // 上下限相等不合法
    QVERIFY(!Protocol::validateThresholds(t, &err));
    QVERIFY(err.contains(QStringLiteral("温度")));

    t = ThresholdRow();
    t.humHigh = 101.0;
    QVERIFY(!Protocol::validateThresholds(t, &err));

    t = ThresholdRow();
    t.lightLow = 0.0;
    QVERIFY(!Protocol::validateThresholds(t, &err));

    t = ThresholdRow();
    t.co2High = 300.0;
    QVERIFY(!Protocol::validateThresholds(t, &err));
}

void TestCore::alarmRaiseHysteresisResolve()
{
    RuleEngine rules;
    ThresholdRow th;
    th.tempHigh = 28.0;

    // 28.4 触发高温告警（警告）
    auto sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 28.4, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.first().metric, QStringLiteral("temperature"));
    QCOMPARE(sigs.first().kind, QStringLiteral("high"));
    QVERIFY(sigs.first().active);
    QCOMPARE(sigs.first().level, QStringLiteral("warning"));
    QVERIFY(rules.isAlarmActive(QStringLiteral("客厅"), QStringLiteral("temperature"), QStringLiteral("high")));

    // 28.2 仍高于回差线 27.5，告警保持，只刷新当前值，不重复新建
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 28.2, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QVERIFY(sigs.first().active);
    QCOMPARE(sigs.first().level, QStringLiteral("warning"));
    QVERIFY(sigs.first().message.contains(QStringLiteral("28.2")));
    QVERIFY(rules.isAlarmActive(QStringLiteral("客厅"), QStringLiteral("temperature"), QStringLiteral("high")));

    // 升温到 31.2 -> 升级为严重
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 31.2, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.first().level, QStringLiteral("critical"));

    // 降到 27.6：仍在回差带内，告警保持，但等级由严重降回警告（需更新记录）
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 27.6, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QVERIFY(sigs.first().active);
    QCOMPARE(sigs.first().level, QStringLiteral("warning"));

    // 27.6 无变化时不重复更新
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 27.6, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 0);

    // 降到 27.4：低于 27.5，告警恢复
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 27.4, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QVERIFY(!sigs.first().active);
    QCOMPARE(sigs.first().metric, QStringLiteral("temperature"));
    QVERIFY(!rules.isAlarmActive(QStringLiteral("客厅"), QStringLiteral("temperature"), QStringLiteral("high")));

    // 再次升温可重新触发
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("客厅"), 28.6, 60, 300, 600), th);
    QCOMPARE(sigs.size(), 1);
    QVERIFY(sigs.first().active);
}

void TestCore::alarmEscalationAndRecovery()
{
    RuleEngine rules;
    ThresholdRow th; // 默认：humHigh 80, humLow 40, lightLow 200, co2High 1000

    // 湿度 87 -> 警告；92 -> 严重（一次遥测 4 项指标中只应出现湿度告警）
    auto sigs = rules.evaluateAlarms(makeSample(QStringLiteral("厨房"), 25, 86, 400, 700), th);
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.first().metric, QStringLiteral("humidity"));
    QCOMPARE(sigs.first().level, QStringLiteral("warning"));

    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("厨房"), 25, 92, 400, 700), th);
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.first().level, QStringLiteral("critical"));

    // 湿度 77：低于 80-5=75？否，77 > 75，保持活跃，且降级为 warning 需要更新
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("厨房"), 25, 77, 400, 700), th);
    QCOMPARE(sigs.size(), 1);
    QCOMPARE(sigs.first().level, QStringLiteral("warning"));
    QVERIFY(sigs.first().active);

    // 湿度 74：低于 75，恢复
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("厨房"), 25, 74, 400, 700), th);
    QCOMPARE(sigs.size(), 1);
    QVERIFY(!sigs.first().active);

    // 一次遥测同时触发光照低 + CO2 高
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("书房"), 25, 60, 120, 1300), th);
    QCOMPARE(sigs.size(), 2);
    bool hasLight = false, hasCo2 = false;
    for (const auto &s : sigs) {
        if (s.metric == QLatin1String("light") && s.active && s.kind == QLatin1String("low"))
            hasLight = true;
        if (s.metric == QLatin1String("co2") && s.active && s.level == QLatin1String("critical"))
            hasCo2 = true;
    }
    QVERIFY(hasLight);
    QVERIFY(hasCo2);

    // 正常数据：无告警
    sigs = rules.evaluateAlarms(makeSample(QStringLiteral("主卧"), 25, 55, 350, 650), th);
    QCOMPARE(sigs.size(), 0);
}

void TestCore::autoPolicyFan()
{
    RuleEngine rules;
    ThresholdRow th; // tempHigh 28.0

    // 29.0℃ 且风扇关 -> 开 2 档
    auto props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 29.0, 60, 300, 600, act(0, false, 0, false)),
                                    th, true, 10000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().cmd, QStringLiteral("set_fan"));
    QCOMPARE(props.first().params.value(QStringLiteral("level")).toInt(), 2);
    QVERIFY(props.first().reason.contains(QStringLiteral("29.0")));

    // 30.2℃ 且 1 档 -> 升 3 档（清冷却后立即评估）
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 30.2, 60, 300, 600, act(1, false, 0, false)),
                               th, true, 20000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().params.value(QStringLiteral("level")).toInt(), 3);

    // 28.4℃ 且 3 档 -> 降为 2 档
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 28.4, 60, 300, 600, act(3, false, 0, false)),
                               th, true, 30000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().params.value(QStringLiteral("level")).toInt(), 2);

    // 28.4℃ 且 2 档 -> 保持，不下发
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 28.4, 60, 300, 600, act(2, false, 0, false)),
                               th, true, 40000);
    QVERIFY(props.isEmpty());
    QVERIFY(!rules.isAlarmActive(QStringLiteral("客厅"), QStringLiteral("temperature"), QStringLiteral("high")));

    // 27.5℃ 且 2 档 -> 处于 [27.2, 28) 回差带，保持
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 27.5, 60, 300, 600, act(2, false, 0, false)),
                               th, true, 50000);
    QVERIFY(props.isEmpty());

    // 27.1℃ 且 2 档 -> 关风扇
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("客厅"), 27.1, 60, 300, 600, act(2, false, 0, false)),
                               th, true, 60000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().cmd, QStringLiteral("set_fan"));
    QCOMPARE(props.first().params.value(QStringLiteral("level")).toInt(), 0);
}

void TestCore::autoPolicyFanCooldown()
{
    RuleEngine rules;
    ThresholdRow th;
    const TelemetrySample s = makeSample(QStringLiteral("客厅"), 29.5, 60, 300, 600, act(0, false, 0, false));

    auto props = rules.evaluateAuto(s, th, true, 100000);
    QCOMPARE(props.size(), 1);

    // 1.2 秒后设备尚未反馈（仍在冷却期），不重复下发
    props = rules.evaluateAuto(s, th, true, 101200);
    QVERIFY(props.isEmpty());

    // 超过 2 秒冷却期，若设备仍未执行才会重试
    props = rules.evaluateAuto(s, th, true, 102000);
    QCOMPARE(props.size(), 1);

    // 清除冷却后可立即再次评估
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(s, th, true, 102100);
    QCOMPARE(props.size(), 1);
}

void TestCore::autoPolicyLight()
{
    RuleEngine rules;
    ThresholdRow th; // lightLow 200

    // 光照 90 lux，灯关 -> 自动开灯 80%
    auto props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 55, 90, 600, act(0, false, 0, false)),
                                    th, true, 1000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().cmd, QStringLiteral("set_light"));
    QVERIFY(props.first().params.value(QStringLiteral("on")).toBool());
    QCOMPARE(props.first().params.value(QStringLiteral("brightness")).toInt(), 80);

    // 已经开灯 80% -> 不重复
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 55, 90, 600, act(0, true, 80, false)),
                               th, true, 2000);
    QVERIFY(props.isEmpty());

    // 开灯但亮度只有 30% -> 补到 80%
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 55, 90, 600, act(0, true, 30, false)),
                               th, true, 3000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().params.value(QStringLiteral("brightness")).toInt(), 80);

    // 光照充足（即使灯开着）-> 不自动关灯
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 55, 600, 600, act(0, true, 80, false)),
                               th, true, 4000);
    QVERIFY(props.isEmpty());
}

void TestCore::autoPolicyHumidifier()
{
    RuleEngine rules;
    ThresholdRow th; // humLow 40

    // 35% -> 开加湿
    auto props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 35, 300, 600, act(0, false, 0, false)),
                                    th, true, 1000);
    QCOMPARE(props.size(), 1);
    QCOMPARE(props.first().cmd, QStringLiteral("set_humidifier"));
    QVERIFY(props.first().params.value(QStringLiteral("on")).toBool());

    // 42% 且加湿器开着 -> 处于 [40, 45) 区间，保持
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 42, 300, 600, act(0, false, 0, true)),
                               th, true, 2000);
    QVERIFY(props.isEmpty());

    // 46% 且加湿器开着 -> 关
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 46, 300, 600, act(0, false, 0, true)),
                               th, true, 3000);
    QCOMPARE(props.size(), 1);
    QVERIFY(!props.first().params.value(QStringLiteral("on")).toBool());

    // 35% 且加湿器关 -> 开（同时灯光偏暗会一起给出补光建议）
    rules.resetAutoCooldown();
    props = rules.evaluateAuto(makeSample(QStringLiteral("主卧"), 25, 35, 90, 600, act(0, false, 0, false)),
                               th, true, 4000);
    QCOMPARE(props.size(), 2);
}

void TestCore::autoPolicyDisabled()
{
    RuleEngine rules;
    ThresholdRow th;
    const TelemetrySample s = makeSample(QStringLiteral("主卧"), 32, 30, 50, 2000, act(0, false, 0, false));

    // 房间未开启自动
    th.autoEnabled = false;
    QVERIFY(rules.evaluateAuto(s, th, true, 1000).isEmpty());

    // 房间开启但全局总开关关闭
    th.autoEnabled = true;
    QVERIFY(rules.evaluateAuto(s, th, false, 1000).isEmpty());
}

QTEST_APPLESS_MAIN(TestCore)
#include "tst_core.moc"
