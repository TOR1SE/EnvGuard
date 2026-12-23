#pragma once

#include "core/types.h"

#include <QHash>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QWidget>

class DeviceManager;
class DataCache;
class KpiCard;
class GaugeWidget;
class MultiRoomChart;
class RoomCard;
class QComboBox;
class QGridLayout;
class QLabel;

// 总览看板：KPI + 实时仪表 + 多房间温度对比 + 房间状态卡片
class OverviewPage : public QWidget
{
    Q_OBJECT

public:
    OverviewPage(DeviceManager *dm, const DataCache *cache, QWidget *parent = nullptr);

    void setKnownRooms(const QStringList &rooms);
    void refreshAll();

public slots:
    void onTelemetry(const TelemetrySample &sample);
    void onDeviceChanged();
    void onAlarmSignal(const AlarmRow &row, bool isNew);
    void setThresholds(const QVector<ThresholdRow> &rows);
    void setAlarmCount(int count);

    Q_INVOKABLE void selectGaugeRoom(const QString &room);

signals:
    void roomRequested(const QString &room);

private slots:
    void onGaugeRoomChanged(int index);
    void onCardClicked(const QString &room);

private:
    void ensureRoom(const QString &room);
    const ThresholdRow *thresholdFor(const QString &room) const;
    void updateKpis();
    void updateGauges();
    void updateCompare();
    void updateCard(const QString &room);

    DeviceManager *m_dm = nullptr;
    const DataCache *m_cache = nullptr;
    QStringList m_rooms;
    QMap<QString, RoomCard *> m_cards;
    QGridLayout *m_grid = nullptr;
    QComboBox *m_gaugeCombo = nullptr;
    QLabel *m_gaugeSub = nullptr;
    GaugeWidget *m_gTemp = nullptr;
    GaugeWidget *m_gHum = nullptr;
    GaugeWidget *m_gLight = nullptr;
    GaugeWidget *m_gCo2 = nullptr;
    MultiRoomChart *m_compare = nullptr;
    KpiCard *m_kpiOnline = nullptr;
    KpiCard *m_kpiTemp = nullptr;
    KpiCard *m_kpiHum = nullptr;
    KpiCard *m_kpiAlarm = nullptr;
    QHash<QString, ThresholdRow> m_thresholds;
    QHash<QString, int> m_roomAlarmCount;
    int m_alarmCount = 0;
};
