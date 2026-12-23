#include "ui/overviewpage.h"

#include "net/devicemanager.h"
#include "ui/charts.h"
#include "ui/datacache.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QtMath>

OverviewPage::OverviewPage(DeviceManager *dm, const DataCache *cache, QWidget *parent)
    : QWidget(parent)
    , m_dm(dm)
    , m_cache(cache)
{
    setObjectName(QStringLiteral("page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---------------- KPI 行 ----------------
    auto *kpiRow = new QHBoxLayout;
    kpiRow->setSpacing(14);
    m_kpiOnline = new KpiCard(QStringLiteral("在线设备"), QStringLiteral("kpiAccentBlue"),
                              QStringLiteral("等待模拟器或 ESP32 节点接入"), this);
    m_kpiTemp = new KpiCard(QStringLiteral("平均温度"), QStringLiteral("kpiAccentAmber"),
                            QStringLiteral("在线房间实时平均温度"), this);
    m_kpiHum = new KpiCard(QStringLiteral("平均湿度"), QStringLiteral("kpiAccentTeal"),
                           QStringLiteral("在线房间实时平均湿度"), this);
    m_kpiAlarm = new KpiCard(QStringLiteral("未恢复告警"), QStringLiteral("kpiAccentRed"),
                             QStringLiteral("所有指标运行正常"), this);
    kpiRow->addWidget(m_kpiOnline, 1);
    kpiRow->addWidget(m_kpiTemp, 1);
    kpiRow->addWidget(m_kpiHum, 1);
    kpiRow->addWidget(m_kpiAlarm, 1);
    root->addLayout(kpiRow);

    // ---------------- 中部：仪表 + 对比图 ----------------
    auto *midRow = new QHBoxLayout;
    midRow->setSpacing(14);

    auto *gaugeCard = makeCard(this);
    auto *gaugeLay = new QVBoxLayout(gaugeCard);
    gaugeLay->setContentsMargins(18, 14, 18, 10);
    gaugeLay->setSpacing(4);
    auto *gaugeHead = new QHBoxLayout;
    gaugeHead->setSpacing(8);
    gaugeHead->addWidget(makeLabel(QStringLiteral("实时仪表"), QStringLiteral("cardTitle"), gaugeCard));
    m_gaugeSub = makeLabel(QStringLiteral("当前房间"), QStringLiteral("cardSub"), gaugeCard);
    gaugeHead->addWidget(m_gaugeSub);
    gaugeHead->addStretch(1);
    m_gaugeCombo = new QComboBox(gaugeCard);
    m_gaugeCombo->setMinimumWidth(104);
    m_gaugeCombo->setFixedHeight(32);
    gaugeHead->addWidget(m_gaugeCombo);
    gaugeLay->addLayout(gaugeHead);

    auto *gaugeRow = new QHBoxLayout;
    gaugeRow->setSpacing(2);
    m_gTemp = new GaugeWidget(QStringLiteral("温度"), QStringLiteral("℃"), 0, 50, 1, gaugeCard);
    m_gHum = new GaugeWidget(QStringLiteral("湿度"), QStringLiteral("%"), 0, 100, 1, gaugeCard);
    m_gLight = new GaugeWidget(QStringLiteral("光照"), QStringLiteral("lux"), 0, 1200, 0, gaugeCard);
    m_gCo2 = new GaugeWidget(QStringLiteral("CO₂"), QStringLiteral("ppm"), 0, 2000, 0, gaugeCard);
    for (GaugeWidget *g : {m_gTemp, m_gHum, m_gLight, m_gCo2}) {
        g->setMinimumHeight(132);
        gaugeRow->addWidget(g, 1);
    }
    gaugeLay->addLayout(gaugeRow, 1);
    midRow->addWidget(gaugeCard, 5);

    auto *chartCard = makeCard(this);
    auto *chartLay = new QVBoxLayout(chartCard);
    chartLay->setContentsMargins(18, 14, 14, 8);
    chartLay->setSpacing(2);
    auto *chartHead = new QHBoxLayout;
    chartHead->addWidget(makeLabel(QStringLiteral("多房间温度对比"), QStringLiteral("cardTitle"), chartCard));
    chartHead->addWidget(makeLabel(QStringLiteral("近 3 分钟 · 单位 ℃"), QStringLiteral("cardSub"), chartCard));
    chartHead->addStretch(1);
    chartLay->addLayout(chartHead);
    m_compare = new MultiRoomChart(chartCard);
    chartLay->addWidget(m_compare, 1);
    midRow->addWidget(chartCard, 7);

    root->addLayout(midRow, 1);

    // ---------------- 底部：房间卡片 ----------------
    auto *roomHead = new QHBoxLayout;
    roomHead->addWidget(makeLabel(QStringLiteral("房间实时状态"), QStringLiteral("cardTitle"), this));
    roomHead->addWidget(makeLabel(QStringLiteral("点击卡片进入房间监控与手动控制"), QStringLiteral("cardSub"), this));
    roomHead->addStretch(1);
    root->addLayout(roomHead);

    m_grid = new QGridLayout;
    m_grid->setHorizontalSpacing(14);
    m_grid->setVerticalSpacing(14);
    root->addLayout(m_grid);

    connect(m_gaugeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OverviewPage::onGaugeRoomChanged);
}

void OverviewPage::setKnownRooms(const QStringList &rooms)
{
    for (const QString &room : rooms)
        ensureRoom(room);
    m_rooms = m_gaugeCombo->count() > 0 ? m_rooms : rooms;
    refreshAll();
}

void OverviewPage::ensureRoom(const QString &room)
{
    if (room.isEmpty() || m_cards.contains(room))
        return;
    m_rooms.append(room);
    auto *card = new RoomCard(room, this);
    connect(card, &RoomCard::clicked, this, &OverviewPage::onCardClicked);
    const int index = m_cards.size();
    m_cards.insert(room, card);
    m_grid->addWidget(card, index / 4, index % 4);
    m_grid->setColumnStretch(index % 4, 1);

    const bool old = m_gaugeCombo->blockSignals(true);
    m_gaugeCombo->addItem(room, room);
    m_gaugeCombo->blockSignals(old);
    if (m_gaugeCombo->count() == 1)
        onGaugeRoomChanged(0);
}

const ThresholdRow *OverviewPage::thresholdFor(const QString &room) const
{
    auto it = m_thresholds.constFind(room);
    if (it == m_thresholds.constEnd())
        return nullptr;
    return &it.value();
}

void OverviewPage::onGaugeRoomChanged(int index)
{
    Q_UNUSED(index);
    updateGauges();
}

void OverviewPage::onCardClicked(const QString &room)
{
    emit roomRequested(room);
}

void OverviewPage::selectGaugeRoom(const QString &room)
{
    const int idx = m_gaugeCombo->findData(room);
    if (idx >= 0)
        m_gaugeCombo->setCurrentIndex(idx);
}

void OverviewPage::onTelemetry(const TelemetrySample &sample)
{
    if (!m_cards.contains(sample.room)) {
        ensureRoom(sample.room);
        if (auto *card = m_cards.value(sample.room))
            m_grid->addWidget(card, (m_cards.size() - 1) / 4, (m_cards.size() - 1) % 4);
    }
    updateKpis();
    updateGauges();
    updateCompare();
    updateCard(sample.room);
}

void OverviewPage::onDeviceChanged()
{
    const auto devs = m_dm->devices();
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {
        if (!m_cards.contains(it.value().room))
            ensureRoom(it.value().room);
    }
    m_rooms = QStringList();
    for (int i = 0; i < m_gaugeCombo->count(); ++i)
        m_rooms << m_gaugeCombo->itemData(i).toString();
    refreshAll();
}

void OverviewPage::onAlarmSignal(const AlarmRow &row, bool isNew)
{
    if (row.status == QLatin1String("active") && isNew) {
        m_roomAlarmCount[row.room] = m_roomAlarmCount.value(row.room, 0) + 1;
    } else if (row.status == QLatin1String("resolved")) {
        m_roomAlarmCount[row.room] = qMax(0, m_roomAlarmCount.value(row.room, 0) - 1);
    }
    updateCard(row.room);
}

void OverviewPage::setThresholds(const QVector<ThresholdRow> &rows)
{
    m_thresholds.clear();
    for (const ThresholdRow &r : rows)
        m_thresholds.insert(r.room, r);
    updateGauges();
    for (const QString &room : m_rooms)
        updateCard(room);
}

void OverviewPage::setAlarmCount(int count)
{
    m_alarmCount = count;
    updateKpis();
}

void OverviewPage::refreshAll()
{
    for (const QString &room : m_rooms)
        updateCard(room);
    updateKpis();
    updateGauges();
    updateCompare();
}

void OverviewPage::updateKpis()
{
    const auto devs = m_dm->devices();
    int online = 0, total = devs.size(), n = 0;
    double sumT = 0.0, sumH = 0.0;
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {
        if (it.value().online)
            ++online;
        if (it.value().online && it.value().hasTelemetry) {
            sumT += it.value().latest.temperature;
            sumH += it.value().latest.humidity;
            ++n;
        }
    }
    m_kpiOnline->setValue(QStringLiteral("%1 / %2").arg(online).arg(total));
    m_kpiOnline->setSub(total > 0 ? (online == total ? QStringLiteral("全部设备在线") : QStringLiteral("部分设备离线，等待重连"))
                                  : QStringLiteral("等待模拟器或 ESP32 节点接入"));
    m_kpiTemp->setValue(n > 0 ? QStringLiteral("%1 ℃").arg(QString::number(sumT / n, 'f', 1)) : QStringLiteral("--"));
    m_kpiHum->setValue(n > 0 ? QStringLiteral("%1 %").arg(QString::number(sumH / n, 'f', 1)) : QStringLiteral("--"));
    m_kpiAlarm->setValue(m_alarmCount > 0 ? QStringLiteral("%1 条").arg(m_alarmCount) : QStringLiteral("0 条"));
    m_kpiAlarm->setValueColor(m_alarmCount > 0 ? Theme::Danger : Theme::SuccessDark);
    m_kpiAlarm->setSub(m_alarmCount > 0 ? QStringLiteral("未恢复告警（含已确认），请及时处理")
                                        : QStringLiteral("所有指标均在阈值范围内"));
}

void OverviewPage::updateGauges()
{
    const QString room = m_gaugeCombo->currentData().toString();
    const QString deviceId = m_dm->deviceIdOfRoom(room);
    DeviceInfo info;
    const bool has = !deviceId.isEmpty() && m_dm->deviceInfo(deviceId, &info);
    m_gaugeSub->setText(room.isEmpty() ? QStringLiteral("当前房间") : QStringLiteral("· %1").arg(room));

    if (!has || !info.online || !info.hasTelemetry) {
        for (GaugeWidget *g : {m_gTemp, m_gHum, m_gLight, m_gCo2}) {
            g->clearValue();
            g->setAccent(Theme::Muted);
            g->setHint(has && !info.online ? QStringLiteral("设备离线") : QStringLiteral("等待数据"));
        }
        return;
    }

    const TelemetrySample &s = info.latest;
    const ThresholdRow *th = thresholdFor(room);
    const auto colorOf = [](bool alarm, const QColor &normal) { return alarm ? Theme::Danger : normal; };

    bool tempAlarm = false, humAlarm = false, lightAlarm = false, co2Alarm = false;
    if (th) {
        tempAlarm = s.temperature > th->tempHigh || s.temperature < th->tempLow;
        humAlarm = s.humidity > th->humHigh || s.humidity < th->humLow;
        lightAlarm = s.light < th->lightLow;
        co2Alarm = s.co2 > th->co2High;
    }
    m_gTemp->setValue(s.temperature);
    m_gTemp->setAccent(colorOf(tempAlarm, Theme::metricColor(QStringLiteral("temperature"))));
    m_gTemp->setHint(th ? QStringLiteral("上限 %1℃").arg(th->tempHigh, 0, 'f', 1) : QStringLiteral("温度"));

    m_gHum->setValue(s.humidity);
    m_gHum->setAccent(colorOf(humAlarm, Theme::metricColor(QStringLiteral("humidity"))));
    m_gHum->setHint(th ? QStringLiteral("%1–%2%").arg(th->humLow, 0, 'f', 0).arg(th->humHigh, 0, 'f', 0)
                       : QStringLiteral("湿度"));

    m_gLight->setValue(s.light);
    m_gLight->setAccent(colorOf(lightAlarm, Theme::metricColor(QStringLiteral("light"))));
    m_gLight->setHint(th ? QStringLiteral("下限 %1 lux").arg(qRound64(th->lightLow)) : QStringLiteral("光照"));

    m_gCo2->setValue(s.co2);
    m_gCo2->setAccent(colorOf(co2Alarm, Theme::metricColor(QStringLiteral("co2"))));
    m_gCo2->setHint(th ? QStringLiteral("上限 %1 ppm").arg(qRound64(th->co2High)) : QStringLiteral("CO₂"));
}

void OverviewPage::updateCompare()
{
    if (m_cache)
        m_compare->setSeries(m_cache->byMetric(QStringLiteral("temperature")));
}

void OverviewPage::updateCard(const QString &room)
{
    auto cardIt = m_cards.find(room);
    if (cardIt == m_cards.end())
        return;
    RoomCard *card = cardIt.value();
    const QString deviceId = m_dm->deviceIdOfRoom(room);
    DeviceInfo info;
    if (deviceId.isEmpty() || !m_dm->deviceInfo(deviceId, &info)) {
        card->setNoDevice(room);
        return;
    }

    RoomCard::Status status = RoomCard::Status::Offline;
    QString text = QStringLiteral("离线");
    if (info.online) {
        const bool alarm = m_roomAlarmCount.value(room, 0) > 0;
        const ActuatorState &a = info.latest.actuators;
        const bool active = a.fanLevel > 0 || a.lightOn || a.humidifierOn;
        const ThresholdRow *th = thresholdFor(room);
        if (alarm) {
            status = RoomCard::Status::Alarm;
            text = QStringLiteral("告警");
        } else if (active) {
            status = RoomCard::Status::Regulating;
            text = (th && th->autoEnabled) ? QStringLiteral("自动调节中") : QStringLiteral("运行中");
        } else {
            status = RoomCard::Status::Comfort;
            text = QStringLiteral("舒适");
        }
    }
    card->setData(info, status, text);
}
