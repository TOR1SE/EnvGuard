#pragma once

#include "core/types.h"

#include <QHash>
#include <QVector>
#include <QWidget>

class DeviceManager;
class DataCache;
class GaugeWidget;
class MetricChart;
class SwitchButton;
class QButtonGroup;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

// 房间监控页：实时仪表 + 设备控制（手动/自动）+ 实时趋势
class RoomPage : public QWidget
{
    Q_OBJECT

public:
    RoomPage(DeviceManager *dm, const DataCache *cache, QWidget *parent = nullptr);

    void setRooms(const QStringList &rooms);
    void setThresholds(const QVector<ThresholdRow> &rows);
    void setMasterAuto(bool on);
    void onCommandResult(const CommandResult &result);
    void refreshView();

    QString currentRoom() const { return m_room; }

    Q_INVOKABLE void selectRoom(const QString &room);
    Q_INVOKABLE void setRoomAuto(bool on);
    Q_INVOKABLE void setChartMetric(const QString &metric);
    Q_INVOKABLE void triggerFan(int level);
    Q_INVOKABLE void triggerLight(bool on, int brightness = -1);
    Q_INVOKABLE void triggerHumidifier(bool on);

signals:
    void thresholdEdited(const ThresholdRow &row);
    void thresholdEditRequested();
    void notice(const QString &text, bool error);

private slots:
    void onRoomComboChanged(int index);
    void onAutoSwitchToggled(bool on);
    void onFanButtonClicked();
    void onLightSwitchToggled(bool on);
    void onBrightnessSliderMoved(int value);
    void onBrightnessReleased();
    void onHumSwitchToggled(bool on);
    void onMetricButtonClicked();

private:
    const ThresholdRow *thresholdFor(const QString &room) const;
    bool effectiveAuto() const;
    bool canManualControl() const;
    double thresholdValue(const QString &metric) const;
    void updateGauges(const DeviceInfo &info);
    void updateStrategyHint(const DeviceInfo &info);
    void updateControls(const DeviceInfo &info);
    void updateChart(bool fullReload);
    void setFeedback(const QString &state, const QString &text, const QString &sub);
    void showPending(const QString &cmd, const QString &paramsText);

    DeviceManager *m_dm = nullptr;
    const DataCache *m_cache = nullptr;

    QComboBox *m_roomCombo = nullptr;
    QLabel *m_onlinePill = nullptr;
    QLabel *m_modeTag = nullptr;
    QLabel *m_roomSub = nullptr;
    QLabel *m_thresholdHint = nullptr;
    QLabel *m_strategyLabel = nullptr;
    QLabel *m_chartSub = nullptr;
    QLabel *m_brightnessLabel = nullptr;
    QLabel *m_feedback = nullptr;
    QLabel *m_feedbackSub = nullptr;
    QLabel *m_lockHint = nullptr;
    SwitchButton *m_autoSwitch = nullptr;
    SwitchButton *m_lightSwitch = nullptr;
    SwitchButton *m_humSwitch = nullptr;
    QButtonGroup *m_fanGroup = nullptr;
    QButtonGroup *m_metricGroup = nullptr;
    QPushButton *m_fanBtns[4] = {nullptr, nullptr, nullptr, nullptr};
    QPushButton *m_metricBtns[4] = {nullptr, nullptr, nullptr, nullptr};
    QSlider *m_brightnessSlider = nullptr;
    GaugeWidget *m_gTemp = nullptr;
    GaugeWidget *m_gHum = nullptr;
    GaugeWidget *m_gLight = nullptr;
    GaugeWidget *m_gCo2 = nullptr;
    MetricChart *m_chart = nullptr;

    QString m_room = QStringLiteral("客厅");
    QString m_metric = QStringLiteral("temperature");
    QHash<QString, ThresholdRow> m_thresholds;
    bool m_masterAuto = true;
    bool m_updating = false;
};
