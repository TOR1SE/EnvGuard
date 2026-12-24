// 截图/视频取证驱动：仅在开启 ENVGUARD_BUILD_CAPTURE 时编译，不进入正式安装包。
// 启动真实的 MainWindow（复用全部业务代码），由外部脚本同时启动 EnvSim 注入数据：
//   --out <dir>           按时间表截图（12 张界面图）
//   --demo --frames <dir> 按 4 分钟演示时间表操作界面，并每 0.5 秒抓取一帧用于录制演示视频
#include "core/types.h"
#include "ui/alarmpage.h"
#include "ui/commpage.h"
#include "ui/historypage.h"
#include "ui/mainwindow.h"
#include "ui/overviewpage.h"
#include "ui/roompage.h"
#include "ui/strategypage.h"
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
    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("演示录制模式（约 4.6 分钟时间表）"));
    QCommandLineOption framesOpt(QStringLiteral("frames"), QStringLiteral("演示帧输出目录（配合 --demo）"),
                                 QStringLiteral("dir"));
    QCommandLineOption fpsOpt(QStringLiteral("fps"), QStringLiteral("演示帧率（默认 2）"), QStringLiteral("n"),
                              QStringLiteral("2"));
    parser.addOption(outOpt);
    parser.addOption(dbOpt);
    parser.addOption(portOpt);
    parser.addOption(logOpt);
    parser.addOption(demoOpt);
    parser.addOption(framesOpt);
    parser.addOption(fpsOpt);
    parser.process(app);

    const QString outDir = parser.value(outOpt);
    const bool demo = parser.isSet(demoOpt);
    if (!demo && outDir.isEmpty()) {
        qCritical("缺少 --out 参数");
        return 2;
    }
    if (!outDir.isEmpty())
        QDir().mkpath(outDir);

    regTypes();
    Theme::apply(app);

    MainWindow w(parser.value(dbOpt), quint16(parser.value(portOpt).toInt()));
    w.move(-4000, -4000); // 移出屏幕：grab() 不依赖窗口可见位置，避免录制时干扰桌面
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
            qInfo().noquote() << QStringLiteral("[grab] %1 %2x%3").arg(name).arg(pm.width()).arg(pm.height());
        else
            qWarning().noquote() << QStringLiteral("[grab] 保存失败 %1").arg(path);
    };

    if (demo) {
        // ---------------- 演示录制模式（与 tools/make_video.py 的解说字幕时间轴对应） ----------------
        const QString framesDir = parser.value(framesOpt);
        if (!framesDir.isEmpty()) {
            QDir().mkpath(framesDir);
            const int fps = qMax(1, parser.value(fpsOpt).toInt());
            auto *timer = new QTimer(&w);
            auto *counter = new int(0);
            QObject::connect(timer, &QTimer::timeout, &w, [&w, framesDir, counter]() {
                const QPixmap pm = w.grab();
                const QString path = QDir(framesDir).filePath(
                    QStringLiteral("f_%1.jpg").arg((*counter)++, 5, 10, QLatin1Char('0')));
                pm.save(path, "JPG", 88);
            });
            timer->start(1000 / fps);
        }

        // 0–36s：总览看板，数据接入与自动冷却过程
        // 36s：进入房间监控，查看客厅自动调节
        at(36000, [&]() {
            call(1);
            QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("客厅")));
        });
        // 48s：关闭客厅自动 -> 手动 3 档风扇 -> 灯光 70% -> 加湿器
        at(48000, [&]() { QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, false)); });
        at(52000, [&]() { QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 3)); });
        at(58000, [&]() { QMetaObject::invokeMethod(room, "triggerLight", Q_ARG(bool, true), Q_ARG(int, 70)); });
        at(63000, [&]() { QMetaObject::invokeMethod(room, "triggerHumidifier", Q_ARG(bool, true)); });
        // 68s：恢复客厅自动；74s：切到主卧并显示湿度曲线
        at(68000, [&]() { QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, true)); });
        at(74000, [&]() {
            QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("主卧")));
            QMetaObject::invokeMethod(room, "setChartMetric", Q_ARG(QString, QStringLiteral("humidity")));
        });
        // 102s：阈值与策略页；118s 关闭总开关；128s 重新打开
        at(102000, [&]() { call(2); });
        at(118000, [&]() { QMetaObject::invokeMethod(&w, "onMasterToggleRequested", Q_ARG(bool, false)); });
        at(128000, [&]() { QMetaObject::invokeMethod(&w, "onMasterToggleRequested", Q_ARG(bool, true)); });
        // 136s：告警中心；152s 确认第一条告警
        at(136000, [&]() { call(3); });
        at(152000, [&]() { QMetaObject::invokeMethod(alarm, "ackFirstActive", Qt::DirectConnection); });
        // 160s：历史数据（环境采样）；178s 切到控制记录
        at(160000, [&]() {
            call(4);
            QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 0));
        });
        at(178000, [&]() { QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 1)); });
        // 190s：通信日志；198s 选中 command；214s 选中 telemetry
        at(190000, [&]() { call(5); });
        at(198000, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("command"))); });
        at(214000, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("telemetry"))); });
        // 222s：回到总览，查看厨房（CO2 告警红表）；238s 切到主卧
        at(222000, [&]() {
            call(0);
            QMetaObject::invokeMethod(overview, "selectGaugeRoom", Q_ARG(QString, QStringLiteral("厨房")));
        });
        at(238000, [&]() { QMetaObject::invokeMethod(overview, "selectGaugeRoom", Q_ARG(QString, QStringLiteral("主卧"))); });
        at(279000, [&]() {
            w.close();
            QCoreApplication::quit();
        });
        qInfo().noquote() << QStringLiteral("[capture] 演示录制已排程，帧目录 %1").arg(framesDir);
        return app.exec();
    }

    // ---------------- 截图模式（12 张界面图） ----------------
    at(26500, [&]() { grab(QStringLiteral("01_overview.png")); });

    // 房间监控：客厅切到手动 -> 3 档风扇 -> 抓取控制反馈
    at(29000, [&]() {
        call(1);
        QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("客厅")));
        QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, false));
    });
    at(31000, [&]() { QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 3)); });
    at(33000, [&]() { grab(QStringLiteral("02_room_manual.png")); });

    // 恢复客厅自动，切到主卧（自动补光 + 加湿），趋势图切到湿度
    at(33800, [&]() { QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, true)); });
    at(34400, [&]() {
        QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("主卧")));
        QMetaObject::invokeMethod(room, "setChartMetric", Q_ARG(QString, QStringLiteral("humidity")));
    });
    at(44500, [&]() { grab(QStringLiteral("03_room_auto.png")); });

    at(45200, [&]() { call(2); });
    at(47000, [&]() { grab(QStringLiteral("04_strategy.png")); });

    at(47600, [&]() { call(3); });
    at(50300, [&]() { QMetaObject::invokeMethod(alarm, "ackFirstActive", Qt::DirectConnection); });
    at(51800, [&]() { grab(QStringLiteral("05_alarms.png")); });

    at(52400, [&]() {
        call(4);
        QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 0));
    });
    at(54200, [&]() { grab(QStringLiteral("06_history_telemetry.png")); });
    at(54700, [&]() { QMetaObject::invokeMethod(history, "setTab", Q_ARG(int, 1)); });
    at(56300, [&]() { grab(QStringLiteral("07_history_commands.png")); });

    at(56900, [&]() { call(5); });
    at(57700, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("command"))); });
    at(58800, [&]() { grab(QStringLiteral("08_comm_log_command.png")); });
    at(59300, [&]() { QMetaObject::invokeMethod(comm, "selectFirstOfType", Q_ARG(QString, QStringLiteral("telemetry"))); });
    at(60400, [&]() { grab(QStringLiteral("09_comm_log_telemetry.png")); });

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

    qInfo().noquote() << QStringLiteral("[capture] 截图计划已排程，输出目录 %1").arg(outDir);
    return app.exec();
}
