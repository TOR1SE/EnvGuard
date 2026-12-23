#include "simdevice.h"

#include "core/protocol.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QList>
#include <QTextStream>
#include <QTimer>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

QList<SimDevice::Profile> allProfiles()
{
    QList<SimDevice::Profile> list;

    // 客厅：西晒、温度偏高，用于演示“温度超限 -> 自动开风扇 -> 回落后关闭”闭环
    SimDevice::Profile living;
    living.deviceId = QStringLiteral("env-living-01");
    living.room = QStringLiteral("客厅");
    living.ambientTemp = 31.2;
    living.initTemp = 29.4;
    living.ambientHum = 60.0;
    living.initHum = 59.0;
    living.baseLux = 520.0;
    living.initLux = 505.0;
    living.ambientCo2 = 620.0;
    living.initCo2 = 640.0;
    list.append(living);

    // 主卧：拉窗帘、偏暗且干燥，用于演示自动补光与加湿
    SimDevice::Profile bedroom;
    bedroom.deviceId = QStringLiteral("env-bedroom-01");
    bedroom.room = QStringLiteral("主卧");
    bedroom.ambientTemp = 26.4;
    bedroom.initTemp = 26.1;
    bedroom.ambientHum = 33.5;
    bedroom.initHum = 36.5;
    bedroom.baseLux = 85.0;
    bedroom.initLux = 88.0;
    bedroom.ambientCo2 = 560.0;
    bedroom.initCo2 = 590.0;
    list.append(bedroom);

    // 书房：电脑主机散热，温度偏高
    SimDevice::Profile study;
    study.deviceId = QStringLiteral("env-study-01");
    study.room = QStringLiteral("书房");
    study.ambientTemp = 29.9;
    study.initTemp = 29.1;
    study.ambientHum = 52.0;
    study.initHum = 51.0;
    study.baseLux = 360.0;
    study.initLux = 365.0;
    study.ambientCo2 = 780.0;
    study.initCo2 = 790.0;
    list.append(study);

    // 厨房：湿度偏高；内置烹饪场景使 CO2 在 35~75 秒短时升高后回落
    SimDevice::Profile kitchen;
    kitchen.deviceId = QStringLiteral("env-kitchen-01");
    kitchen.room = QStringLiteral("厨房");
    kitchen.ambientTemp = 25.3;
    kitchen.initTemp = 25.0;
    kitchen.ambientHum = 84.0;
    kitchen.initHum = 83.5;
    kitchen.baseLux = 300.0;
    kitchen.initLux = 292.0;
    kitchen.ambientCo2 = 720.0;
    kitchen.initCo2 = 700.0;
    kitchen.cookingScenario = true;
    list.append(kitchen);

    return list;
}

QList<SimDevice::Profile> selectProfiles(const QString &devicesArg)
{
    const QList<SimDevice::Profile> all = allProfiles();
    if (devicesArg.trimmed().isEmpty())
        return all;
    QList<SimDevice::Profile> selected;
    const QStringList keys = devicesArg.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const SimDevice::Profile &p : all) {
        QString shortKey = p.deviceId;
        shortKey.remove(QStringLiteral("env-"));
        shortKey.remove(QStringLiteral("-01"));
        if (keys.contains(shortKey) || keys.contains(p.room) || keys.contains(p.deviceId))
            selected.append(p);
    }
    return selected;
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("EnvSim"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("EnvGuard 室内环境设备模拟器（TCP + JSON 行协议）"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption hostOpt(QStringLiteral("host"), QStringLiteral("Qt 服务端地址"), QStringLiteral("host"),
                               QStringLiteral("127.0.0.1"));
    QCommandLineOption portOpt(QStringLiteral("port"), QStringLiteral("Qt 服务端端口"), QStringLiteral("port"),
                               QString::number(Protocol::kDefaultPort));
    QCommandLineOption periodOpt(QStringLiteral("period"), QStringLiteral("遥测上报周期（毫秒）"), QStringLiteral("ms"),
                                 QStringLiteral("1200"));
    QCommandLineOption hbOpt(QStringLiteral("heartbeat"), QStringLiteral("心跳周期（毫秒）"), QStringLiteral("ms"),
                             QString::number(Protocol::kHeartbeatMs));
    QCommandLineOption devOpt(QStringLiteral("devices"),
                              QStringLiteral("启用的模拟设备，逗号分隔：living,bedroom,study,kitchen"),
                              QStringLiteral("list"), QString());
    QCommandLineOption scenarioOpt(QStringLiteral("no-scenario"), QStringLiteral("关闭厨房烹饪 CO2 场景"));
    parser.addOption(hostOpt);
    parser.addOption(portOpt);
    parser.addOption(periodOpt);
    parser.addOption(hbOpt);
    parser.addOption(devOpt);
    parser.addOption(scenarioOpt);
    parser.process(app);

    const QString host = parser.value(hostOpt);
    bool okPort = false;
    const int port = parser.value(portOpt).toInt(&okPort);
    if (!okPort || port <= 0 || port > 65535) {
        QTextStream(stderr) << QStringLiteral("端口参数无效：") << parser.value(portOpt) << Qt::endl;
        return 2;
    }
    const int period = qMax(200, parser.value(periodOpt).toInt());
    const int heartbeat = qMax(500, parser.value(hbOpt).toInt());
    const bool scenario = !parser.isSet(scenarioOpt);

    const QList<SimDevice::Profile> profiles = selectProfiles(parser.value(devOpt));
    if (profiles.isEmpty()) {
        QTextStream(stderr) << QStringLiteral("没有匹配的模拟设备") << Qt::endl;
        return 2;
    }

    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);
    out << QStringLiteral("==============================================================\n")
        << QStringLiteral(" EnvSim 室内环境设备模拟器 v1.0.0\n")
        << QStringLiteral(" 目标网关: %1:%2 | 遥测周期 %3 ms | 心跳周期 %4 ms | 场景: %5\n")
               .arg(host).arg(port).arg(period).arg(heartbeat)
               .arg(scenario ? QStringLiteral("开启") : QStringLiteral("关闭"))
        << QStringLiteral(" 模拟设备: ");
    for (const SimDevice::Profile &p : profiles)
        out << p.room << QLatin1Char(' ');
    out << QStringLiteral("\n==============================================================") << Qt::endl;

    QList<SimDevice *> devices;
    for (const SimDevice::Profile &p : profiles) {
        auto *d = new SimDevice(p, host, quint16(port), period, heartbeat, scenario, &app);
        QObject::connect(d, &SimDevice::logLine, &app, [&out](const QString &line) {
            out << line << Qt::endl;
        });
        devices.append(d);
    }
    for (SimDevice *d : devices)
        d->start();

    return app.exec();
}
