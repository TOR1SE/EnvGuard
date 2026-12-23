#pragma once

#include "core/types.h"

#include <QMainWindow>
#include <QStringList>

class QButtonGroup;
class QLabel;
class QStackedWidget;
class QThread;
class QTimer;
class SwitchButton;

class DeviceManager;
class Engine;
class DataCache;
class OverviewPage;
class RoomPage;
class StrategyPage;
class AlarmPage;
class HistoryPage;
class CommPage;

// 主窗口：左侧导航 + 顶部状态栏 + 六个功能页面，负责界面层与通信层/数据引擎的协调
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(const QString &dbPath, quint16 port, QWidget *parent = nullptr);
    ~MainWindow() override;

    bool serverListening() const;
    quint16 serverPort() const;

    Q_INVOKABLE void gotoPage(int index);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    // 通信层事件
    void onTelemetry(const TelemetrySample &sample);
    void onDeviceUpdated(const QString &deviceId);
    void onDeviceOnlineChanged(const QString &deviceId, bool online, const QString &reason);
    void onCommandFinished(const CommandResult &result);
    void onFrameLogged(const LogFrame &frame);
    void onNotice(const QString &text, bool error);

    // 数据引擎事件
    void onEngineInitialized(bool ok, const QString &message);
    void onAlarmRaised(const AlarmRow &row, bool isNew);
    void onAlarmsChanged();
    void onAlarmCountChanged(int count);
    void onThresholdsLoaded(const QVector<ThresholdRow> &rows);
    void onThresholdSaved(bool ok, const QString &message);
    void onAutoMasterChanged(bool on);
    void onEngineCommandRequested(const QString &deviceId, const QString &cmd, const QJsonObject &params,
                                  const QString &source, const QString &reason);
    void onExportFinished(const QString &kind, bool ok, const QString &path, int rows, const QString &message);

    // 界面交互事件
    void onThresholdEdited(const ThresholdRow &row);
    void onMasterToggleRequested(bool on);
    void onRoomRequested(const QString &room);
    void onClockTick();

private:
    void buildUi();
    void buildServices(const QString &dbPath, quint16 port);
    void buildConnections();
    void navigateTo(int index);
    void updateHeaderStatus();
    void updateRoomsIfNeeded();
    void positionToast();
    void showToast(const QString &text, bool error = false, bool success = false);

    DeviceManager *m_dm = nullptr;
    Engine *m_engine = nullptr;
    QThread *m_engineThread = nullptr;
    DataCache *m_cache = nullptr;

    QWidget *m_central = nullptr;
    QWidget *m_sidebar = nullptr;
    QWidget *m_header = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_navGroup = nullptr;
    QLabel *m_pageTitle = nullptr;
    QLabel *m_pageSubtitle = nullptr;
    QLabel *m_clockLabel = nullptr;
    QLabel *m_onlinePill = nullptr;
    QLabel *m_sideOnline = nullptr;
    QLabel *m_sidePort = nullptr;
    QLabel *m_sideDb = nullptr;
    SwitchButton *m_headerAutoSwitch = nullptr;
    QLabel *m_toast = nullptr;
    QTimer *m_toastTimer = nullptr;
    QTimer *m_clockTimer = nullptr;

    OverviewPage *m_overview = nullptr;
    RoomPage *m_room = nullptr;
    StrategyPage *m_strategy = nullptr;
    AlarmPage *m_alarm = nullptr;
    HistoryPage *m_history = nullptr;
    CommPage *m_comm = nullptr;

    QString m_dbPath;
    QStringList m_rooms;
    bool m_engineReady = false;
    bool m_firstAutoEvent = true;
    bool m_masterAuto = true;
    bool m_serverOk = false;
    QString m_serverError;
};
