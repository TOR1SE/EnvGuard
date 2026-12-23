// 截图/视频取证驱动：仅在开启 ENVGUARD_BUILD_CAPTURE 时编译，不进入正式安装包。
// 启动真实的 MainWindow（复用全部业务代码），由外部脚本同时启动 EnvSim 注入数据，
// 按时间表切换到指定页面与状态，用 QWidget::grab() 导出界面截图。
#include "core/types.h"
#include "ui/alarmpage.h"
#include "ui/commpage.h"
#include "ui/historypage.h"
#include "ui/mainwindow.h"
#include "ui/overviewpage.h"
#include "ui/roompage.h"
#include "ui/theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QPixmap>
#include <QTimer>
#include <functional>

namespace {

void regTypes()
{
    qRegisterMetaType<ActuatorState>("ActuatorState");
    qRegisterMetaType<TelemetrySample>("TelemetrySample");
    qRegisterMetaType<DeviceInfo>("DeviceInfo");
    qRegisterMetaType<ThresholdRow>("ThresholdRow");
    qRegisterMetaType<AlarmRow>("AlarmRow");
    qRegisterMetaType<TelemetryRow>("TelemetryRow");
    qRegisterMetaType<CommandRow>("CommandRow");
    qRegisterMetaType<CommandResult>("CommandResult");
    qRegisterMetaType<LogFrame>("LogFrame");
    qRegisterMetaType<QVector<ThresholdRow>>("QVector<ThresholdRow>");
    qRegisterMetaType<QVector<AlarmRow>>("QVector<AlarmRow>");
    qRegisterMetaType<QVector<TelemetryRow>>("QVector<TelemetryRow>");
    qRegisterMetaType<QVector<CommandRow>>("QVector<CommandRow>");
    qRegisterMetaType<QVector<LogFrame>>("QVector<LogFrame>");
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("EnvGuardCapture"));

    QCommandLineParser parser;
    QCommandLineOption outOpt(QStringLiteral("out"), QStringLiteral("截图输出目录"), QStringLiteral("dir"));
    QCommandLineOption dbOpt(QStringLiteral("db"), QStringLiteral("数据库路径"), QStringLiteral("path"));
    QCommandLineOption portOpt(QStringLiteral("port"), QStringLiteral("监听端口"), QStringLiteral("port"),
                               QStringLiteral("9560"));
    QCommandLineOption logOpt(QStringLiteral("log"), QStringLiteral("日志路径"), QStringLiteral("path"));
    parser.addOption(outOpt);
    parser.addOption(dbOpt);
    parser.addOption(portOpt);
    parser.addOption(logOpt);
    parser.process(app);

    const QString outDir = parser.value(outOpt);
    if (outDir.isEmpty()) {
        qCritical("缺少 --out 参数");
        return 2;
    }
    QDir().mkpath(outDir);

    regTypes();
    Theme::apply(app);

    MainWindow w(parser.value(dbOpt), quint16(parser.value(portOpt).toInt()));
    w.move(-4000, -4000); // 移出屏幕，避免抓图时抢占焦点
    w.show();

    RoomPage *room = w.findChild<RoomPage *>();
    OverviewPage *overview = w.findChild<OverviewPage *>();
    AlarmPage *alarm = w.findChild<AlarmPage *>();
    HistoryPage *history = w.findChild<HistoryPage *>();
    CommPage *comm = w.findChild<CommPage *>();

    auto at = [&](int ms, const std::function<void()> &fn) {
        QTimer::singleShot(ms, Qt::PreciseTimer, &w, fn);
    };
    auto call = [&](int page) { QMetaObject::invokeMethod(&w, "gotoPage", Qt::DirectConnection, Q_ARG(int, page)); };
    auto grab = [&](const QString &name) {
        const QPixmap pm = w.grab();
        const QString path = QDir(outDir).filePath(name);
        if (pm.save(path))
            qInfo().noquote() << QStringLiteral("[grab] %1 %2x%3 t=%4")
                                     .arg(name).arg(pm.width()).arg(pm.height())
                                     .arg(QDateTime::currentMSecsSinceEpoch() % 100000);
        else
            qWarning().noquote() << QStringLiteral("[grab] 保存失败 %1").arg(path);
    };

    // 0s 时已显示总览，等待模拟器接入并积累数据；按时间表依次采集各页面
    at(26500, [&]() { grab(QStringLiteral("01_overview.png")); });

    // 房间监控：客厅切到手动 -> 3 档风扇 -> 抓取控制反馈
    at(29000, [&]() {
        call(1);
        QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("客厅")));
        QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, false));
    });
    at(31000, [&]() { QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 3)); });
    at(33000, [&]() { grab(QStringLiteral("02_room_manual.png")); });

    // 恢复客厅自动，切到主卧（自动补光 + 加湿），趋势图切到湿度看加湿器启停
    at(33800, [&]() { QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, true)); });
    at(34400, [&]() {
        QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("主卧")));
        QMetaObject::invokeMethod(room, "setChartMetric", Q_ARG(QString, QStringLiteral("humidity")));
    });
    at(44500, [&]() { grab(QStringLiteral("03_room_auto.png")); });

    // 阈值与策略
    at(45200, [&]() { call(2); });
    at(47000, [&]() { grab(QStringLiteral("04_strategy.png")); });

    // 告警中心：先确认第一条未确认告警
    at(47600, [&]() { call(3); });
    at(50300, [&]() { QMetaObject::invokeMethod(alarm, "ackFirstActive", Qt::DirectConnection); });
    at(51800, [&]() { grab(QStringLiteral("05_alarms.png")); });

    // 历史数据：环境采样 / 控制记录
    at(52400, [&]() {
        call(4);
        QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 0));
    });
    at(54200, [&]() { grab(QStringLiteral("06_history_telemetry.png")); });
    at(54700, [&]() { QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 1)); });
    at(56300, [&]() { grab(QStringLiteral("07_history_commands.png")); });

    // 通信日志：选中一条下发的 command 报文 + 一条 telemetry 报文
    at(56900, [&]() { call(5); });
    at(57700, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("command"))); });
    at(58800, [&]() { grab(QStringLiteral("08_comm_log_command.png")); });
    at(59300, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("telemetry"))); });
    at(60400, [&]() { grab(QStringLiteral("09_comm_log_telemetry.png")); });

    // 回到总览：积累更长曲线后的稳定状态（厨房 CO2 告警出现）
    at(61000, [&]() {
        call(0);
        QMetaObject::invokeMethod(overview, "selectGaugeRoom", Q_ARG(QString, QStringLiteral("客厅")));
    });
    at(66800, [&]() { grab(QStringLiteral("10_overview_settled.png")); });
    at(67400, [&]() { QMetaObject::invokeMethod(overview, "selectGaugeRoom", Q_ARG(QString, QStringLiteral("厨房"))); });
    at(68600, [&]() { grab(QStringLiteral("11_overview_kitchen.png")); });
    at(69200, [&]() { call(3); });
    at(71200, [&]() { grab(QStringLiteral("12_alarms_co2.png")); });
    at(71800, [&]() {
        w.close();
        QCoreApplication::quit();
    });

    qInfo().noquote() << QStringLiteral("[capture] 计划已排程，输出目录 %1").arg(outDir);
    return app.exec();
}
