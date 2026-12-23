#include "ui/mainwindow.h"

#include "core/protocol.h"
#include "data/engine.h"
#include "net/devicemanager.h"
#include "ui/alarmpage.h"
#include "ui/commpage.h"
#include "ui/datacache.h"
#include "ui/historypage.h"
#include "ui/overviewpage.h"
#include "ui/roompage.h"
#include "ui/strategypage.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <QButtonGroup>
#include <QCloseEvent>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QPushButton>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace {

const char *kNavNames[] = { "总览看板", "房间监控", "阈值与策略", "告警中心", "历史数据", "通信日志" };

const char *kPageTitles[] = {
    "总览看板",
    "房间监控",
    "阈值与策略",
    "告警中心",
    "历史数据",
    "通信日志",
};

const char *kPageSubs[] = {
    "各房间环境状态一览、实时仪表与多房间温度对比",
    "环境指标仪表、手动/自动控制与实时趋势曲线",
    "自动调节策略总开关与各房间告警阈值配置",
    "越限告警记录、确认处理与 CSV 导出",
    "环境采样与控制指令历史查询、筛选与导出",
    "设备上下行报文、协议错误与指令应答追踪",
};

} // namespace

MainWindow::MainWindow(const QString &dbPath, quint16 port, QWidget *parent)
    : QMainWindow(parent)
    , m_dbPath(dbPath)
{
    setWindowTitle(QStringLiteral("室内环境管家 — 室内环境检测与智能调节系统"));
    setWindowIcon(Theme::appIcon(64));
    resize(1440, 900);
    setMinimumSize(1280, 740);

    m_rooms = QStringList{QStringLiteral("客厅"), QStringLiteral("主卧"), QStringLiteral("书房"), QStringLiteral("厨房")};

    // 通信层先就绪：页面创建时可直接读取设备状态
    m_cache = new DataCache;
    m_dm = new DeviceManager(this);
    m_serverOk = m_dm->start(port, &m_serverError);
    if (!m_serverOk)
        qCritical().noquote() << QStringLiteral("[网关] TCP 端口 %1 监听失败：%2").arg(port).arg(m_serverError);
    else
        qInfo().noquote() << QStringLiteral("[网关] TCP 服务已监听 0.0.0.0:%1").arg(m_dm->port());

    buildUi();

    // 数据引擎放到独立工作线程，先建连接再启动初始化，避免信号丢失
    m_engineThread = new QThread(this);
    m_engineThread->setObjectName(QStringLiteral("envguard-engine"));
    m_engine = new Engine;
    m_engine->moveToThread(m_engineThread);
    connect(m_engineThread, &QThread::finished, m_engine, &QObject::deleteLater);
    buildConnections();
    m_engineThread->start();
    QMetaObject::invokeMethod(m_engine, "initialize", Qt::QueuedConnection, Q_ARG(QString, m_dbPath));

    if (!m_serverOk) {
        QTimer::singleShot(500, this, [this]() {
            showToast(QStringLiteral("TCP 端口监听失败：%1").arg(m_serverError), true);
        });
    }

    updateHeaderStatus();
    onClockTick();
}

MainWindow::~MainWindow()
{
    // 析构时兜底关闭工作线程（正常路径已在 closeEvent 中完成）
    if (m_engine && m_engineThread && m_engineThread->isRunning()) {
        QMetaObject::invokeMethod(m_engine, "shutdown", Qt::BlockingQueuedConnection);
        m_engineThread->quit();
        m_engineThread->wait(3000);
    }
}

bool MainWindow::serverListening() const
{
    return m_serverOk;
}

quint16 MainWindow::serverPort() const
{
    return m_dm ? m_dm->port() : 0;
}

void MainWindow::buildUi()
{
    m_central = new QWidget(this);
    m_central->setObjectName(QStringLiteral("root"));
    setCentralWidget(m_central);

    auto *rootLay = new QHBoxLayout(m_central);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    // ======================= 侧边栏 =======================
    m_sidebar = new QWidget(m_central);
    m_sidebar->setObjectName(QStringLiteral("sidebar"));
    m_sidebar->setFixedWidth(212);
    auto *sideLay = new QVBoxLayout(m_sidebar);
    sideLay->setContentsMargins(16, 20, 16, 16);
    sideLay->setSpacing(0);

    auto *brandRow = new QHBoxLayout;
    brandRow->setSpacing(10);
    auto *logo = new QLabel(m_sidebar);
    logo->setPixmap(Theme::appIcon(64).pixmap(42, 42));
    logo->setFixedSize(42, 42);
    brandRow->addWidget(logo);
    auto *brandCol = new QVBoxLayout;
    brandCol->setSpacing(0);
    brandCol->addWidget(makeLabel(QStringLiteral("室内环境管家"), QStringLiteral("brandTitle"), m_sidebar));
    brandCol->addWidget(makeLabel(QStringLiteral("EnvGuard · 智能调节"), QStringLiteral("brandSub"), m_sidebar));
    brandRow->addLayout(brandCol, 1);
    sideLay->addLayout(brandRow);
    sideLay->addSpacing(26);

    sideLay->addWidget(makeLabel(QStringLiteral("功能导航"), QStringLiteral("navSection"), m_sidebar));
    sideLay->addSpacing(8);

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);
    for (int i = 0; i < 6; ++i) {
        auto *btn = new QPushButton(QString::fromUtf8(kNavNames[i]), m_sidebar);
        btn->setObjectName(QStringLiteral("navBtn"));
        btn->setCheckable(true);
        btn->setFixedHeight(42);
        btn->setCursor(Qt::PointingHandCursor);
        m_navGroup->addButton(btn, i);
        sideLay->addWidget(btn);
        if (i < 5)
            sideLay->addSpacing(6);
    }
    m_navGroup->button(0)->setChecked(true);

    sideLay->addStretch(1);

    auto *sideCard = new QFrame(m_sidebar);
    sideCard->setObjectName(QStringLiteral("sideCard"));
    auto *scLay = new QVBoxLayout(sideCard);
    scLay->setContentsMargins(12, 10, 12, 10);
    scLay->setSpacing(2);
    scLay->addWidget(makeLabel(QStringLiteral("设备连接"), QStringLiteral("sideKey"), sideCard));
    m_sideOnline = makeLabel(QStringLiteral("● 设备在线 0 / 0"), QStringLiteral("sideVal"), sideCard);
    scLay->addWidget(m_sideOnline);
    scLay->addSpacing(4);
    scLay->addWidget(makeLabel(QStringLiteral("TCP 网关"), QStringLiteral("sideKey"), sideCard));
    m_sidePort = makeLabel(QStringLiteral("0.0.0.0 : %1").arg(m_dm->port()), QStringLiteral("sideVal"), sideCard);
    scLay->addWidget(m_sidePort);
    scLay->addSpacing(4);
    scLay->addWidget(makeLabel(QStringLiteral("数据存储"), QStringLiteral("sideKey"), sideCard));
    m_sideDb = makeLabel(QStringLiteral("SQLite · 初始化中…"), QStringLiteral("sideVal"), sideCard);
    m_sideDb->setWordWrap(true);
    scLay->addWidget(m_sideDb);
    scLay->addSpacing(2);
    scLay->addWidget(makeLabel(QStringLiteral("EnvGuard v1.0.0"), QStringLiteral("sideKey"), sideCard));
    sideLay->addWidget(sideCard);

    rootLay->addWidget(m_sidebar);

    // ======================= 右侧区域 =======================
    auto *right = new QWidget(m_central);
    auto *rightLay = new QVBoxLayout(right);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->setSpacing(0);

    // 顶栏
    m_header = new QWidget(right);
    m_header->setObjectName(QStringLiteral("header"));
    m_header->setFixedHeight(68);
    auto *headLay = new QHBoxLayout(m_header);
    headLay->setContentsMargins(24, 0, 24, 0);
    headLay->setSpacing(12);

    auto *titleCol = new QVBoxLayout;
    titleCol->setSpacing(1);
    titleCol->setContentsMargins(0, 0, 0, 0);
    m_pageTitle = makeLabel(QString::fromUtf8(kPageTitles[0]), QStringLiteral("pageTitle"), m_header);
    m_pageSubtitle = makeLabel(QString::fromUtf8(kPageSubs[0]), QStringLiteral("pageSubtitle"), m_header);
    titleCol->addWidget(m_pageTitle);
    titleCol->addWidget(m_pageSubtitle);
    headLay->addLayout(titleCol);
    headLay->addStretch(1);

    headLay->addWidget(makeLabel(QStringLiteral("自动调节"), QStringLiteral("autoLabel"), m_header));
    m_headerAutoSwitch = new SwitchButton(m_header);
    m_headerAutoSwitch->setCheckedSilent(true);
    m_headerAutoSwitch->setToolTip(QStringLiteral("自动调节总开关：控制所有房间是否由策略自动下发命令"));
    headLay->addWidget(m_headerAutoSwitch);

    auto *vsep = new QFrame(m_header);
    vsep->setFixedSize(1, 24);
    vsep->setStyleSheet(QStringLiteral("background:#E5EAF3; border:none;"));
    headLay->addSpacing(2);
    headLay->addWidget(vsep);
    headLay->addSpacing(2);

    m_onlinePill = makeLabel(QStringLiteral("● 设备在线 0 / 0"), QStringLiteral("pill"), m_header);
    m_onlinePill->setProperty("state", QStringLiteral("offline"));
    headLay->addWidget(m_onlinePill);

    m_clockLabel = makeLabel(QStringLiteral("--"), QStringLiteral("clockLabel"), m_header);
    m_clockLabel->setMinimumWidth(150);
    m_clockLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headLay->addWidget(m_clockLabel);
    rightLay->addWidget(m_header);

    // 页面容器
    auto *content = new QWidget(right);
    auto *contentLay = new QVBoxLayout(content);
    contentLay->setContentsMargins(20, 16, 20, 16);
    contentLay->setSpacing(0);

    m_stack = new QStackedWidget(content);
    m_overview = new OverviewPage(m_dm, m_cache, m_stack);
    m_room = new RoomPage(m_dm, m_cache, m_stack);
    m_strategy = new StrategyPage(m_stack);
    m_alarm = new AlarmPage(m_stack);
    m_history = new HistoryPage(m_stack);
    m_comm = new CommPage(m_stack);
    m_stack->addWidget(m_overview);
    m_stack->addWidget(m_room);
    m_stack->addWidget(m_strategy);
    m_stack->addWidget(m_alarm);
    m_stack->addWidget(m_history);
    m_stack->addWidget(m_comm);
    contentLay->addWidget(m_stack);
    rightLay->addWidget(content, 1);

    rootLay->addWidget(right, 1);

    // 初始化房间列表
    m_overview->setKnownRooms(m_rooms);
    m_room->setRooms(m_rooms);
    m_alarm->setRooms(m_rooms);
    m_room->setMasterAuto(true);

    // 提示气泡（浮层，不参与布局）
    m_toast = new QLabel(m_central);
    m_toast->setObjectName(QStringLiteral("toast"));
    m_toast->setAlignment(Qt::AlignCenter);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_toast->hide();
    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);
    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    m_clockTimer->start();

    connect(m_navGroup, &QButtonGroup::idClicked, this, &MainWindow::navigateTo);
}

void MainWindow::buildConnections()
{
    // ---------------- 通信层 -> 界面 ----------------
    connect(m_dm, &DeviceManager::telemetryReceived, this, &MainWindow::onTelemetry);
    connect(m_dm, &DeviceManager::deviceUpdated, this, &MainWindow::onDeviceUpdated);
    connect(m_dm, &DeviceManager::deviceOnlineChanged, this, &MainWindow::onDeviceOnlineChanged);
    connect(m_dm, &DeviceManager::frameLogged, this, &MainWindow::onFrameLogged);
    connect(m_dm, &DeviceManager::commandFinished, this, &MainWindow::onCommandFinished);
    connect(m_dm, &DeviceManager::notice, this, &MainWindow::onNotice);

    // ---------------- 通信层 -> 数据引擎（跨线程排队） ----------------
    connect(m_dm, &DeviceManager::telemetryReceived, m_engine, &Engine::ingestTelemetry, Qt::QueuedConnection);
    connect(m_dm, &DeviceManager::commandFinished, m_engine, &Engine::recordCommandResult, Qt::QueuedConnection);

    // ---------------- 数据引擎 -> 界面 ----------------
    connect(m_engine, &Engine::initialized, this, &MainWindow::onEngineInitialized, Qt::QueuedConnection);
    connect(m_engine, &Engine::alarmRaised, this, &MainWindow::onAlarmRaised, Qt::QueuedConnection);
    connect(m_engine, &Engine::alarmsChanged, this, &MainWindow::onAlarmsChanged, Qt::QueuedConnection);
    connect(m_engine, &Engine::activeAlarmCountChanged, this, &MainWindow::onAlarmCountChanged, Qt::QueuedConnection);
    connect(m_engine, &Engine::thresholdsLoaded, this, &MainWindow::onThresholdsLoaded, Qt::QueuedConnection);
    connect(m_engine, &Engine::thresholdSaved, this, &MainWindow::onThresholdSaved, Qt::QueuedConnection);
    connect(m_engine, &Engine::autoMasterChanged, this, &MainWindow::onAutoMasterChanged, Qt::QueuedConnection);
    connect(m_engine, &Engine::commandRequested, this, &MainWindow::onEngineCommandRequested, Qt::QueuedConnection);
    connect(m_engine, &Engine::alarmsLoaded, m_alarm, &AlarmPage::setAlarms, Qt::QueuedConnection);
    connect(m_engine, &Engine::telemetryLoaded, m_history, &HistoryPage::setTelemetryRows, Qt::QueuedConnection);
    connect(m_engine, &Engine::commandsLoaded, m_history, &HistoryPage::setCommandRows, Qt::QueuedConnection);
    connect(m_engine, &Engine::exportFinished, this, &MainWindow::onExportFinished, Qt::QueuedConnection);
    connect(m_engine, &Engine::errorOccurred, this,
            [](const QString &ctx, const QString &msg) { qWarning().noquote() << QStringLiteral("[引擎] %1: %2").arg(ctx, msg); },
            Qt::QueuedConnection);

    // ---------------- 界面交互 ----------------
    connect(m_overview, &OverviewPage::roomRequested, this, &MainWindow::onRoomRequested);
    connect(m_room, &RoomPage::thresholdEdited, this, &MainWindow::onThresholdEdited);
    connect(m_room, &RoomPage::thresholdEditRequested, this, [this]() { navigateTo(2); });
    connect(m_room, &RoomPage::notice, this, &MainWindow::onNotice);
    connect(m_strategy, &StrategyPage::thresholdEdited, this, &MainWindow::onThresholdEdited);
    connect(m_strategy, &StrategyPage::masterAutoRequested, this, &MainWindow::onMasterToggleRequested);
    connect(m_strategy, &StrategyPage::notice, this, &MainWindow::onNotice);
    connect(m_headerAutoSwitch, &SwitchButton::toggled, this, &MainWindow::onMasterToggleRequested);

    connect(m_alarm, &AlarmPage::alarmsQueryRequested, this, [this](int status, const QString &room, int level) {
        QMetaObject::invokeMethod(m_engine, "queryAlarms", Qt::QueuedConnection, Q_ARG(int, status), Q_ARG(QString, room),
                                  Q_ARG(int, level));
    });
    connect(m_alarm, &AlarmPage::ackRequested, this, [this](qint64 id) {
        QMetaObject::invokeMethod(m_engine, "ackAlarm", Qt::QueuedConnection, Q_ARG(qint64, id));
    });
    connect(m_alarm, &AlarmPage::ackAllRequested, this, [this]() {
        QMetaObject::invokeMethod(m_engine, "ackAllAlarms", Qt::QueuedConnection);
    });
    connect(m_alarm, &AlarmPage::exportRequested, this, [this](const QString &path) {
        QMetaObject::invokeMethod(m_engine, "exportAlarmsCsv", Qt::QueuedConnection, Q_ARG(QString, path));
    });
    connect(m_alarm, &AlarmPage::notice, this, &MainWindow::onNotice);

    connect(m_history, &HistoryPage::telemetryQueryRequested, this,
            [this](const QString &room, qint64 fromMs, int limit) {
                QMetaObject::invokeMethod(m_engine, "queryTelemetry", Qt::QueuedConnection, Q_ARG(QString, room),
                                          Q_ARG(qint64, fromMs), Q_ARG(int, limit));
            });
    connect(m_history, &HistoryPage::commandsQueryRequested, this,
            [this](const QString &room, qint64 fromMs, int limit) {
                QMetaObject::invokeMethod(m_engine, "queryCommands", Qt::QueuedConnection, Q_ARG(QString, room),
                                          Q_ARG(qint64, fromMs), Q_ARG(int, limit));
            });
    connect(m_history, &HistoryPage::telemetryExportRequested, this,
            [this](const QString &room, qint64 fromMs, const QString &path) {
                QMetaObject::invokeMethod(m_engine, "exportTelemetryCsv", Qt::QueuedConnection, Q_ARG(QString, room),
                                          Q_ARG(qint64, fromMs), Q_ARG(QString, path));
            });
    connect(m_history, &HistoryPage::commandsExportRequested, this,
            [this](const QString &room, qint64 fromMs, const QString &path) {
                QMetaObject::invokeMethod(m_engine, "exportCommandsCsv", Qt::QueuedConnection, Q_ARG(QString, room),
                                          Q_ARG(qint64, fromMs), Q_ARG(QString, path));
            });
    connect(m_history, &HistoryPage::notice, this, &MainWindow::onNotice);

    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::onClockTick);
}

void MainWindow::navigateTo(int index)
{
    index = qBound(0, index, 5);
    m_stack->setCurrentIndex(index);
    if (auto *btn = m_navGroup->button(index))
        btn->setChecked(true);
    m_pageTitle->setText(QString::fromUtf8(kPageTitles[index]));
    m_pageSubtitle->setText(QString::fromUtf8(kPageSubs[index]));
    if (index == 3)
        m_alarm->refresh();
}

void MainWindow::gotoPage(int index)
{
    navigateTo(index);
}

void MainWindow::updateHeaderStatus()
{
    const int online = m_dm->onlineCount();
    const int total = m_dm->totalCount();
    const QString text = QStringLiteral("● 设备在线 %1 / %2").arg(online).arg(total);
    const QString state = online == 0 ? QStringLiteral("offline") : (online == total ? QStringLiteral("online") : QStringLiteral("warn"));
    m_onlinePill->setText(text);
    m_onlinePill->setProperty("state", state);
    Theme::repolish(m_onlinePill);
    m_sideOnline->setText(text);
    m_sideOnline->setStyleSheet(QStringLiteral("color:%1; font-size:12px; font-weight:600;")
                                    .arg(online == 0 ? QStringLiteral("#64748B")
                                                     : (online == total ? QStringLiteral("#047857") : QStringLiteral("#B45309"))));
}

void MainWindow::updateRoomsIfNeeded()
{
    const auto devs = m_dm->devices();
    bool changed = false;
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {
        const QString &room = it.value().room;
        if (!room.isEmpty() && !m_rooms.contains(room)) {
            m_rooms.append(room);
            changed = true;
        }
    }
    if (!changed)
        return;
    m_overview->setKnownRooms(m_rooms);
    m_room->setRooms(m_rooms);
    m_alarm->setRooms(m_rooms);
}

void MainWindow::positionToast()
{
    if (!m_toast || !m_central || !m_sidebar)
        return;
    const int sidebarW = m_sidebar->width();
    const int x = sidebarW + (m_central->width() - sidebarW - m_toast->width()) / 2;
    const int y = m_central->height() - m_toast->height() - 26;
    m_toast->move(qMax(0, x), qMax(0, y));
}

void MainWindow::showToast(const QString &text, bool error, bool success)
{
    if (!m_toast)
        return;
    // 截图/录屏取证时可关闭浮层提示，避免遮挡界面
    if (qEnvironmentVariableIsSet("ENVGUARD_SILENT_TOAST"))
        return;
    QString t = text;
    if (t.size() > 84)
        t = t.left(83) + QStringLiteral("…");
    m_toast->setText(t);
    m_toast->setProperty("state", error ? QStringLiteral("error") : (success ? QStringLiteral("ok") : QStringLiteral("info")));
    Theme::repolish(m_toast);
    m_toast->adjustSize();
    positionToast();
    m_toast->show();
    m_toast->raise();
    m_toastTimer->start(2800);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    positionToast();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    qInfo().noquote() << QStringLiteral("[网关] 主窗口关闭，正在停止数据引擎并释放端口");
    if (m_engine && m_engineThread && m_engineThread->isRunning()) {
        QMetaObject::invokeMethod(m_engine, "shutdown", Qt::BlockingQueuedConnection);
        m_engineThread->quit();
        m_engineThread->wait(3000);
    }
    if (m_dm)
        m_dm->stop();
    QMainWindow::closeEvent(event);
}

// ===========================================================================
// 通信层事件
// ===========================================================================
void MainWindow::onTelemetry(const TelemetrySample &sample)
{
    m_cache->append(sample);
    m_overview->onTelemetry(sample);
    if (sample.room == m_room->currentRoom())
        m_room->refreshView();
}

void MainWindow::onDeviceUpdated(const QString &deviceId)
{
    Q_UNUSED(deviceId);
    updateRoomsIfNeeded();
    m_overview->onDeviceChanged();
    m_room->refreshView();
    updateHeaderStatus();
}

void MainWindow::onDeviceOnlineChanged(const QString &deviceId, bool online, const QString &reason)
{
    const QString room = m_dm->roomOf(deviceId);
    const QString text = online ? QStringLiteral("设备上线：%1（%2）").arg(room, reason)
                                : QStringLiteral("设备离线：%1（%2）").arg(room, reason);
    qInfo().noquote() << QStringLiteral("[设备]") << text;
    showToast(text, !online);
    updateHeaderStatus();
}

void MainWindow::onCommandFinished(const CommandResult &result)
{
    const QString params = Theme::commandParamsText(result.cmd, Protocol::compactJson(result.params));
    qInfo().noquote() << QStringLiteral("[命令] %1 %2→%3 %4 状态=%5 耗时=%6ms 说明=%7")
                             .arg(result.room, Theme::commandName(result.cmd), params,
                                  Theme::sourceName(result.source), Theme::statusName(result.status))
                             .arg(result.latencyMs)
                             .arg(result.message);
    m_room->onCommandResult(result);
    if (result.status != QLatin1String("ok")) {
        showToast(QStringLiteral("%1 指令%2：%3").arg(result.room, Theme::statusName(result.status), result.message), true);
    } else if (result.source == QLatin1String("auto")) {
        showToast(QStringLiteral("自动调节 · %1：%2").arg(result.room, result.reason), false, true);
    }
}

void MainWindow::onFrameLogged(const LogFrame &frame)
{
    m_comm->appendFrame(frame);
}

void MainWindow::onNotice(const QString &text, bool error)
{
    showToast(text, error);
    if (error)
        qWarning().noquote() << QStringLiteral("[提示]") << text;
    else
        qInfo().noquote() << QStringLiteral("[提示]") << text;
}

// ===========================================================================
// 数据引擎事件
// ===========================================================================
void MainWindow::onEngineInitialized(bool ok, const QString &message)
{
    if (!ok) {
        m_sideDb->setText(QStringLiteral("SQLite 初始化失败"));
        showToast(QStringLiteral("数据库初始化失败：%1").arg(message), true);
        qCritical().noquote() << QStringLiteral("[数据库] 初始化失败：%1").arg(message);
        return;
    }
    m_engineReady = true;
    m_sideDb->setText(QStringLiteral("SQLite 已就绪"));
    qInfo().noquote() << QStringLiteral("[数据库] 已就绪：%1").arg(message);
    QMetaObject::invokeMethod(m_engine, "queryThresholds", Qt::QueuedConnection);
}

void MainWindow::onAlarmRaised(const AlarmRow &row, bool isNew)
{
    m_overview->onAlarmSignal(row, isNew);
    if (row.status == QLatin1String("active") && isNew) {
        const QString text = QStringLiteral("新告警 · %1：%2").arg(row.room, row.message);
        showToast(text, true);
        qWarning().noquote() << QStringLiteral("[告警] 触发") << row.room << row.message;
    } else if (row.status == QLatin1String("resolved")) {
        const QString text = QStringLiteral("告警已恢复 · %1 · %2").arg(row.room, Protocol::metricDisplayName(row.metric));
        showToast(text, false, true);
        qInfo().noquote() << QStringLiteral("[告警] 恢复") << row.room << Protocol::metricDisplayName(row.metric);
    }
}

void MainWindow::onAlarmsChanged()
{
    if (m_alarm->isVisible())
        m_alarm->refresh();
}

void MainWindow::onAlarmCountChanged(int count)
{
    m_overview->setAlarmCount(count);
}

void MainWindow::onThresholdsLoaded(const QVector<ThresholdRow> &rows)
{
    m_overview->setThresholds(rows);
    m_room->setThresholds(rows);
    m_strategy->setThresholds(rows);
}

void MainWindow::onThresholdSaved(bool ok, const QString &message)
{
    showToast(message, !ok, ok);
    if (ok)
        qInfo().noquote() << QStringLiteral("[阈值]") << message;
    else
        qWarning().noquote() << QStringLiteral("[阈值] 保存失败：") << message;
}

void MainWindow::onAutoMasterChanged(bool on)
{
    m_masterAuto = on;
    m_headerAutoSwitch->setCheckedSilent(on);
    m_strategy->setMasterAuto(on);
    m_room->setMasterAuto(on);
    if (!m_firstAutoEvent) {
        showToast(on ? QStringLiteral("自动调节总开关已开启") : QStringLiteral("自动调节总开关已关闭"),
                  false, on);
    }
    m_firstAutoEvent = false;
    qInfo().noquote() << QStringLiteral("[自动调节] 总开关%1").arg(on ? QStringLiteral("开启") : QStringLiteral("关闭"));
}

void MainWindow::onEngineCommandRequested(const QString &deviceId, const QString &cmd, const QJsonObject &params,
                                          const QString &source, const QString &reason)
{
    if (!m_engineReady)
        return;
    m_dm->sendCommand(deviceId, cmd, params, source, reason);
}

void MainWindow::onExportFinished(const QString &kind, bool ok, const QString &path, int rows, const QString &message)
{
    const QString name = kind == QLatin1String("telemetry") ? QStringLiteral("环境采样")
                                                             : (kind == QLatin1String("commands") ? QStringLiteral("控制记录")
                                                                                                    : QStringLiteral("告警记录"));
    if (ok) {
        showToast(QStringLiteral("%1导出成功：%2 条 → %3").arg(name).arg(rows).arg(QDir::toNativeSeparators(path)), false, true);
        qInfo().noquote() << QStringLiteral("[导出] %1 成功：%2 条 → %3").arg(name).arg(rows).arg(QDir::toNativeSeparators(path));
    } else {
        showToast(QStringLiteral("%1导出失败：%2").arg(name, message), true);
        qWarning().noquote() << QStringLiteral("[导出] %1 失败：%2").arg(name, message);
    }
}

// ===========================================================================
// 界面交互事件
// ===========================================================================
void MainWindow::onThresholdEdited(const ThresholdRow &row)
{
    if (!m_engineReady) {
        showToast(QStringLiteral("数据引擎尚未就绪，请稍后再试"), true);
        return;
    }
    QMetaObject::invokeMethod(m_engine, "updateThreshold", Qt::QueuedConnection, Q_ARG(ThresholdRow, row));
}

void MainWindow::onMasterToggleRequested(bool on)
{
    if (!m_engineReady) {
        m_headerAutoSwitch->setCheckedSilent(m_masterAuto);
        return;
    }
    QMetaObject::invokeMethod(m_engine, "setAutoMaster", Qt::QueuedConnection, Q_ARG(bool, on));
}

void MainWindow::onRoomRequested(const QString &room)
{
    navigateTo(1);
    m_room->selectRoom(room);
}

void MainWindow::onClockTick()
{
    m_clockLabel->setText(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
}
