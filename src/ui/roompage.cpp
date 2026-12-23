#include "ui/roompage.h"

#include "net/devicemanager.h"
#include "ui/charts.h"
#include "ui/datacache.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QtMath>

RoomPage::RoomPage(DeviceManager *dm, const DataCache *cache, QWidget *parent)
    : QWidget(parent)
    , m_dm(dm)
    , m_cache(cache)
{
    setObjectName(QStringLiteral("page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---------------- 顶部房间栏 ----------------
    auto *topCard = makeCard(this);
    auto *topLay = new QHBoxLayout(topCard);
    topLay->setContentsMargins(18, 10, 18, 10);
    topLay->setSpacing(10);
    topLay->addWidget(makeLabel(QStringLiteral("监控房间"), QStringLiteral("cardSub"), topCard));
    m_roomCombo = new QComboBox(topCard);
    m_roomCombo->setMinimumWidth(120);
    m_roomCombo->setFixedHeight(34);
    topLay->addWidget(m_roomCombo);
    m_onlinePill = makeLabel(QStringLiteral("● 离线"), QStringLiteral("pill"), topCard);
    m_onlinePill->setProperty("state", QStringLiteral("offline"));
    topLay->addWidget(m_onlinePill);
    topLay->addStretch(1);
    topLay->addWidget(makeLabel(QStringLiteral("本房间自动调节"), QStringLiteral("hintLabel"), topCard));
    m_autoSwitch = new SwitchButton(topCard);
    m_autoSwitch->setToolTip(QStringLiteral("房间级自动调节开关：受顶部“自动调节”总开关控制"));
    topLay->addWidget(m_autoSwitch);
    m_modeTag = makeLabel(QStringLiteral("手动控制"), QStringLiteral("modeTag"), topCard);
    m_modeTag->setProperty("state", QStringLiteral("manual"));
    topLay->addWidget(m_modeTag);
    root->addWidget(topCard);

    // ---------------- 主体两列 ----------------
    auto *body = new QHBoxLayout;
    body->setSpacing(14);

    // ===== 左列：仪表 + 策略状态 =====
    auto *leftCol = new QVBoxLayout;
    leftCol->setSpacing(14);

    auto *gaugeCard = makeCard(this);
    auto *gaugeLay = new QVBoxLayout(gaugeCard);
    gaugeLay->setContentsMargins(18, 14, 18, 12);
    gaugeLay->setSpacing(4);
    auto *gaugeHead = new QHBoxLayout;
    gaugeHead->addWidget(makeLabel(QStringLiteral("环境指标"), QStringLiteral("cardTitle"), gaugeCard));
    m_roomSub = makeLabel(QStringLiteral("客厅 · 实时读数"), QStringLiteral("cardSub"), gaugeCard);
    gaugeHead->addWidget(m_roomSub);
    gaugeHead->addStretch(1);
    gaugeLay->addLayout(gaugeHead);

    auto *gaugeGrid = new QGridLayout;
    gaugeGrid->setHorizontalSpacing(4);
    gaugeGrid->setVerticalSpacing(2);
    m_gTemp = new GaugeWidget(QStringLiteral("温度"), QStringLiteral("℃"), 0, 50, 1, gaugeCard);
    m_gHum = new GaugeWidget(QStringLiteral("湿度"), QStringLiteral("%"), 0, 100, 1, gaugeCard);
    m_gLight = new GaugeWidget(QStringLiteral("光照"), QStringLiteral("lux"), 0, 1200, 0, gaugeCard);
    m_gCo2 = new GaugeWidget(QStringLiteral("CO₂ 浓度"), QStringLiteral("ppm"), 0, 2000, 0, gaugeCard);
    for (GaugeWidget *g : {m_gTemp, m_gHum, m_gLight, m_gCo2}) {
        g->setMinimumHeight(150);
        g->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    gaugeGrid->addWidget(m_gTemp, 0, 0);
    gaugeGrid->addWidget(m_gHum, 0, 1);
    gaugeGrid->addWidget(m_gLight, 1, 0);
    gaugeGrid->addWidget(m_gCo2, 1, 1);
    gaugeGrid->setRowStretch(0, 1);
    gaugeGrid->setRowStretch(1, 1);
    gaugeGrid->setColumnStretch(0, 1);
    gaugeGrid->setColumnStretch(1, 1);
    gaugeLay->addLayout(gaugeGrid, 1);

    auto *hintRow = new QHBoxLayout;
    m_thresholdHint = makeLabel(QStringLiteral("阈值加载中…"), QStringLiteral("hintLabel"), gaugeCard);
    m_thresholdHint->setWordWrap(true);
    hintRow->addWidget(m_thresholdHint, 1);
    auto *editThBtn = new QPushButton(QStringLiteral("修改阈值 →"), gaugeCard);
    editThBtn->setObjectName(QStringLiteral("linkBtn"));
    editThBtn->setCursor(Qt::PointingHandCursor);
    hintRow->addWidget(editThBtn);
    gaugeLay->addLayout(hintRow);
    leftCol->addWidget(gaugeCard, 1);

    auto *strategyCard = makeCard(this);
    auto *strategyLay = new QVBoxLayout(strategyCard);
    strategyLay->setContentsMargins(18, 14, 18, 14);
    strategyLay->setSpacing(6);
    auto *strategyHead = new QHBoxLayout;
    strategyHead->addWidget(makeLabel(QStringLiteral("智能调节状态"), QStringLiteral("cardTitle"), strategyCard));
    strategyHead->addWidget(makeLabel(QStringLiteral("规则引擎实时判定"), QStringLiteral("cardSub"), strategyCard));
    strategyHead->addStretch(1);
    strategyLay->addLayout(strategyHead);
    m_strategyLabel = makeLabel(QStringLiteral("等待设备数据…"), QStringLiteral("hintLabel"), strategyCard);
    m_strategyLabel->setWordWrap(true);
    m_strategyLabel->setTextFormat(Qt::RichText);
    m_strategyLabel->setStyleSheet(QStringLiteral("font-size:12px; color:#475569; line-height: 150%;"));
    strategyLay->addWidget(m_strategyLabel);
    leftCol->addWidget(strategyCard, 0);

    body->addLayout(leftCol, 5);

    // ===== 右列：设备控制 + 实时趋势 =====
    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(14);

    auto *ctrlCard = makeCard(this);
    auto *ctrlLay = new QVBoxLayout(ctrlCard);
    ctrlLay->setContentsMargins(18, 14, 18, 12);
    ctrlLay->setSpacing(10);
    auto *ctrlHead = new QHBoxLayout;
    ctrlHead->addWidget(makeLabel(QStringLiteral("设备控制"), QStringLiteral("cardTitle"), ctrlCard));
    ctrlHead->addWidget(makeLabel(QStringLiteral("指令下发 → 设备应答 → 状态回传"), QStringLiteral("cardSub"), ctrlCard));
    ctrlHead->addStretch(1);
    ctrlLay->addLayout(ctrlHead);

    m_lockHint = makeLabel(QStringLiteral("自动调节中：手动控制已锁定，由策略引擎按阈值自动下发命令"), QString(), ctrlCard);
    m_lockHint->setStyleSheet(QStringLiteral("background-color:#FFF4E5; color:#B45309; border-radius:8px; "
                                             "padding:6px 10px; font-size:12px; font-weight:600;"));
    m_lockHint->setVisible(false);
    ctrlLay->addWidget(m_lockHint);

    // 风扇
    auto *fanRow = new QHBoxLayout;
    fanRow->setSpacing(8);
    auto *fanTitle = makeLabel(QStringLiteral("风扇"), QString(), ctrlCard);
    fanTitle->setStyleSheet(QStringLiteral("font-size:13px; font-weight:600; color:#1E293B;"));
    fanTitle->setFixedWidth(52);
    fanRow->addWidget(fanTitle);
    m_fanGroup = new QButtonGroup(this);
    m_fanGroup->setExclusive(true);
    const QStringList fanNames{QStringLiteral("关"), QStringLiteral("1 档"), QStringLiteral("2 档"), QStringLiteral("3 档")};
    for (int i = 0; i < 4; ++i) {
        auto *b = new QPushButton(fanNames.at(i), ctrlCard);
        b->setObjectName(QStringLiteral("segBtn"));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumWidth(58);
        m_fanGroup->addButton(b, i);
        m_fanBtns[i] = b;
        fanRow->addWidget(b);
    }
    fanRow->addStretch(1);
    ctrlLay->addLayout(fanRow);

    // 灯光
    auto *lightRow = new QHBoxLayout;
    lightRow->setSpacing(8);
    auto *lightTitle = makeLabel(QStringLiteral("灯光"), QString(), ctrlCard);
    lightTitle->setStyleSheet(QStringLiteral("font-size:13px; font-weight:600; color:#1E293B;"));
    lightTitle->setFixedWidth(52);
    lightRow->addWidget(lightTitle);
    m_lightSwitch = new SwitchButton(ctrlCard);
    lightRow->addWidget(m_lightSwitch);
    m_brightnessSlider = new QSlider(Qt::Horizontal, ctrlCard);
    m_brightnessSlider->setRange(1, 100);
    m_brightnessSlider->setValue(60);
    m_brightnessSlider->setCursor(Qt::PointingHandCursor);
    m_brightnessSlider->setStyleSheet(QStringLiteral(
        "QSlider::groove:horizontal { height: 6px; background: #E5EBF4; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #2563EB; border-radius: 3px; }"
        "QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0; border-radius: 8px; "
        "background: #FFFFFF; border: 2px solid #2563EB; }"
        "QSlider::handle:horizontal:disabled { border-color: #C7D2E3; }"
        "QSlider::sub-page:horizontal:disabled { background: #C7D2E3; }"));
    lightRow->addWidget(m_brightnessSlider, 1);
    m_brightnessLabel = makeLabel(QStringLiteral("60%"), QStringLiteral("hintLabel"), ctrlCard);
    m_brightnessLabel->setFixedWidth(42);
    m_brightnessLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    lightRow->addWidget(m_brightnessLabel);
    ctrlLay->addLayout(lightRow);

    // 加湿器
    auto *humRow = new QHBoxLayout;
    humRow->setSpacing(8);
    auto *humTitle = makeLabel(QStringLiteral("加湿器"), QString(), ctrlCard);
    humTitle->setStyleSheet(QStringLiteral("font-size:13px; font-weight:600; color:#1E293B;"));
    humTitle->setFixedWidth(52);
    humRow->addWidget(humTitle);
    m_humSwitch = new SwitchButton(ctrlCard);
    humRow->addWidget(m_humSwitch);
    humRow->addWidget(makeLabel(QStringLiteral("湿度低于下限时自动开启加湿"), QStringLiteral("mutedLabel"), ctrlCard));
    humRow->addStretch(1);
    ctrlLay->addLayout(humRow);

    auto *divider = new QFrame(ctrlCard);
    divider->setFrameShape(QFrame::HLine);
    divider->setStyleSheet(QStringLiteral("color: #EEF2F7; background: #EEF2F7; max-height: 1px; border: none;"));
    ctrlLay->addWidget(divider);

    m_feedback = makeLabel(QStringLiteral("尚未发送控制指令"), QStringLiteral("bigFeedback"), ctrlCard);
    m_feedback->setProperty("state", QStringLiteral("idle"));
    m_feedback->setWordWrap(true);
    m_feedbackSub = makeLabel(QStringLiteral("手动模式下点击按钮/拨动开关即可下发命令，设备应答后显示往返耗时"), QStringLiteral("hintLabel"), ctrlCard);
    m_feedbackSub->setWordWrap(true);
    ctrlLay->addWidget(m_feedback);
    ctrlLay->addWidget(m_feedbackSub);
    rightCol->addWidget(ctrlCard, 0);

    auto *chartCard = makeCard(this);
    auto *chartLay = new QVBoxLayout(chartCard);
    chartLay->setContentsMargins(18, 14, 14, 10);
    chartLay->setSpacing(2);
    auto *chartHead = new QHBoxLayout;
    chartHead->setSpacing(6);
    chartHead->addWidget(makeLabel(QStringLiteral("实时趋势"), QStringLiteral("cardTitle"), chartCard));
    m_chartSub = makeLabel(QStringLiteral("温度 · 近 1 分钟"), QStringLiteral("cardSub"), chartCard);
    chartHead->addWidget(m_chartSub);
    chartHead->addStretch(1);
    m_metricGroup = new QButtonGroup(this);
    m_metricGroup->setExclusive(true);
    const QStringList metricKeys{QStringLiteral("temperature"), QStringLiteral("humidity"), QStringLiteral("light"),
                                 QStringLiteral("co2")};
    const QStringList metricNames{QStringLiteral("温度"), QStringLiteral("湿度"), QStringLiteral("光照"), QStringLiteral("CO₂")};
    for (int i = 0; i < 4; ++i) {
        auto *b = new QPushButton(metricNames.at(i), chartCard);
        b->setObjectName(QStringLiteral("segBtn"));
        b->setCheckable(true);
        b->setProperty("metricKey", metricKeys.at(i));
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral("padding: 4px 10px; font-size: 12px;"));
        m_metricGroup->addButton(b, i);
        m_metricBtns[i] = b;
        chartHead->addWidget(b);
    }
    chartLay->addLayout(chartHead);
    m_chart = new MetricChart(chartCard);
    chartLay->addWidget(m_chart, 1);
    auto *chartFoot = new QHBoxLayout;
    chartFoot->addWidget(makeLabel(QStringLiteral("近 1 分钟 · 每 1.2 秒采样一次 · 红色虚线为当前指标阈值（温度上限 / 湿度下限 / 光照下限 / CO₂ 上限）"),
                                   QStringLiteral("mutedLabel"), chartCard));
    chartFoot->addStretch(1);
    chartLay->addLayout(chartFoot);
    rightCol->addWidget(chartCard, 1);

    body->addLayout(rightCol, 6);
    root->addLayout(body, 1);

    // ---------------- 信号连接 ----------------
    connect(m_roomCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &RoomPage::onRoomComboChanged);
    connect(m_autoSwitch, &SwitchButton::toggled, this, &RoomPage::onAutoSwitchToggled);
    connect(m_fanGroup, &QButtonGroup::idClicked, this, &RoomPage::onFanButtonClicked);
    connect(m_lightSwitch, &SwitchButton::toggled, this, &RoomPage::onLightSwitchToggled);
    connect(m_brightnessSlider, &QSlider::valueChanged, this, &RoomPage::onBrightnessSliderMoved);
    connect(m_brightnessSlider, &QSlider::sliderReleased, this, &RoomPage::onBrightnessReleased);
    connect(m_humSwitch, &SwitchButton::toggled, this, &RoomPage::onHumSwitchToggled);
    connect(m_metricGroup, &QButtonGroup::idClicked, this, &RoomPage::onMetricButtonClicked);
    connect(editThBtn, &QPushButton::clicked, this, &RoomPage::thresholdEditRequested);

    m_metricBtns[0]->setChecked(true);
    m_chart->setMetric(m_metric);
}

const ThresholdRow *RoomPage::thresholdFor(const QString &room) const
{
    auto it = m_thresholds.constFind(room);
    return it == m_thresholds.constEnd() ? nullptr : &it.value();
}

bool RoomPage::effectiveAuto() const
{
    const ThresholdRow *th = thresholdFor(m_room);
    return m_masterAuto && th && th->autoEnabled;
}

bool RoomPage::canManualControl() const
{
    if (effectiveAuto())
        return false;
    const QString deviceId = m_dm->deviceIdOfRoom(m_room);
    DeviceInfo info;
    return !deviceId.isEmpty() && m_dm->deviceInfo(deviceId, &info) && info.online && info.hasTelemetry;
}

double RoomPage::thresholdValue(const QString &metric) const
{
    const ThresholdRow *th = thresholdFor(m_room);
    if (!th)
        return 0.0;
    if (metric == QLatin1String("temperature"))
        return th->tempHigh;
    if (metric == QLatin1String("humidity"))
        return th->humLow;
    if (metric == QLatin1String("light"))
        return th->lightLow;
    if (metric == QLatin1String("co2"))
        return th->co2High;
    return 0.0;
}

void RoomPage::setRooms(const QStringList &rooms)
{
    const bool old = m_roomCombo->blockSignals(true);
    m_roomCombo->clear();
    for (const QString &r : rooms)
        m_roomCombo->addItem(r, r);
    m_roomCombo->blockSignals(old);
    if (m_roomCombo->count() > 0) {
        int idx = m_roomCombo->findData(m_room);
        if (idx < 0)
            idx = 0;
        m_room = m_roomCombo->itemData(idx).toString();
        const bool old2 = m_roomCombo->blockSignals(true);
        m_roomCombo->setCurrentIndex(idx);
        m_roomCombo->blockSignals(old2);
    }
    refreshView();
}

void RoomPage::setThresholds(const QVector<ThresholdRow> &rows)
{
    m_thresholds.clear();
    for (const ThresholdRow &r : rows)
        m_thresholds.insert(r.room, r);
    refreshView();
}

void RoomPage::setMasterAuto(bool on)
{
    m_masterAuto = on;
    refreshView();
}

void RoomPage::selectRoom(const QString &room)
{
    const int idx = m_roomCombo->findData(room);
    if (idx >= 0 && idx != m_roomCombo->currentIndex())
        m_roomCombo->setCurrentIndex(idx);
    else
        refreshView();
}

void RoomPage::onRoomComboChanged(int index)
{
    if (index < 0)
        return;
    m_room = m_roomCombo->itemData(index).toString();
    setFeedback(QStringLiteral("idle"), QStringLiteral("尚未发送控制指令"),
                QStringLiteral("手动模式下点击按钮/拨动开关即可下发命令，设备应答后显示往返耗时"));
    refreshView();
}

void RoomPage::refreshView()
{
    if (m_room.isEmpty())
        return;
    const QString deviceId = m_dm->deviceIdOfRoom(m_room);
    DeviceInfo info;
    const bool has = !deviceId.isEmpty() && m_dm->deviceInfo(deviceId, &info);
    const bool online = has && info.online;

    m_roomSub->setText(QStringLiteral("%1 · 实时读数").arg(m_room));
    m_onlinePill->setText(online ? QStringLiteral("● 在线") : QStringLiteral("● 离线"));
    m_onlinePill->setProperty("state", online ? QStringLiteral("online") : QStringLiteral("offline"));
    Theme::repolish(m_onlinePill);

    // 阈值说明
    const ThresholdRow *th = thresholdFor(m_room);
    if (th) {
        m_thresholdHint->setText(QStringLiteral("阈值：温度 %1–%2℃ · 湿度 %3–%4% · 光照 ≥ %5 lux · CO₂ ≤ %6 ppm")
                                     .arg(QString::number(th->tempLow, 'f', 1), QString::number(th->tempHigh, 'f', 1),
                                          QString::number(th->humLow, 'f', 0), QString::number(th->humHigh, 'f', 0),
                                          QString::number(qRound64(th->lightLow)), QString::number(qRound64(th->co2High))));
    } else {
        m_thresholdHint->setText(QStringLiteral("阈值加载中…"));
    }

    // 自动模式显示
    const bool autoOn = effectiveAuto();
    m_updating = true;
    if (th) {
        m_autoSwitch->setEnabled(true);
        m_autoSwitch->setCheckedSilent(th->autoEnabled);
    } else {
        m_autoSwitch->setEnabled(false);
        m_autoSwitch->setCheckedSilent(false);
    }
    m_updating = false;

    if (autoOn) {
        m_modeTag->setText(QStringLiteral("自动调节中"));
        m_modeTag->setProperty("state", QStringLiteral("auto"));
    } else if (!m_masterAuto) {
        m_modeTag->setText(QStringLiteral("手动模式（总开关关闭）"));
        m_modeTag->setProperty("state", QStringLiteral("manual"));
    } else {
        m_modeTag->setText(QStringLiteral("手动控制"));
        m_modeTag->setProperty("state", QStringLiteral("manual"));
    }
    Theme::repolish(m_modeTag);
    m_lockHint->setVisible(autoOn);

    updateGauges(info);
    updateStrategyHint(info);
    updateControls(info);

    // 图表指标与阈值
    m_chart->setMetric(m_metric);
    m_chart->setThreshold(thresholdValue(m_metric));
    updateChart(true);
}

void RoomPage::updateGauges(const DeviceInfo &info)
{
    const ThresholdRow *th = thresholdFor(m_room);
    const bool ok = info.online && info.hasTelemetry;
    if (!ok) {
        for (GaugeWidget *g : {m_gTemp, m_gHum, m_gLight, m_gCo2}) {
            g->clearValue();
            g->setAccent(Theme::Muted);
            g->setHint(info.online ? QStringLiteral("等待首条遥测") : QStringLiteral("设备离线"));
        }
        return;
    }
    const TelemetrySample &s = info.latest;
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
    m_gTemp->setHint(th ? QStringLiteral("上限 %1℃ / 下限 %2℃").arg(th->tempHigh, 0, 'f', 1).arg(th->tempLow, 0, 'f', 1)
                        : QStringLiteral("温度"));
    m_gHum->setValue(s.humidity);
    m_gHum->setAccent(colorOf(humAlarm, Theme::metricColor(QStringLiteral("humidity"))));
    m_gHum->setHint(th ? QStringLiteral("%1% – %2%").arg(th->humLow, 0, 'f', 0).arg(th->humHigh, 0, 'f', 0)
                       : QStringLiteral("湿度"));
    m_gLight->setValue(s.light);
    m_gLight->setAccent(colorOf(lightAlarm, Theme::metricColor(QStringLiteral("light"))));
    m_gLight->setHint(th ? QStringLiteral("下限 %1 lux").arg(qRound64(th->lightLow)) : QStringLiteral("光照"));
    m_gCo2->setValue(s.co2);
    m_gCo2->setAccent(colorOf(co2Alarm, Theme::metricColor(QStringLiteral("co2"))));
    m_gCo2->setHint(th ? QStringLiteral("上限 %1 ppm").arg(qRound64(th->co2High)) : QStringLiteral("CO₂"));
}

void RoomPage::updateStrategyHint(const DeviceInfo &info)
{
    if (!info.online) {
        m_strategyLabel->setText(QStringLiteral("<span style='color:#B91C1C;'>设备离线：</span>"
                                                "等待设备重新上线后恢复监测与自动调节。"));
        return;
    }
    if (!info.hasTelemetry) {
        m_strategyLabel->setText(QStringLiteral("设备在线，等待首条遥测数据…"));
        return;
    }
    const TelemetrySample &s = info.latest;
    const ThresholdRow *th = thresholdFor(m_room);
    if (!th) {
        m_strategyLabel->setText(QStringLiteral("阈值配置加载中…"));
        return;
    }
    const bool active = effectiveAuto();
    const TelemetrySample &st = s;
    const ThresholdRow &t = *th;

    // 温度
    QString tempLine;
    if (st.temperature >= t.tempHigh + 2.0)
        tempLine = QStringLiteral("温度 %1℃ 超过上限 2℃ 以上，风扇 3 档全速降温").arg(st.temperature, 0, 'f', 1);
    else if (st.temperature > t.tempHigh)
        tempLine = QStringLiteral("温度 %1℃ 超过上限 %2℃，需要开启风扇降温").arg(st.temperature, 0, 'f', 1).arg(t.tempHigh, 0, 'f', 1);
    else if (st.temperature < t.tempLow)
        tempLine = QStringLiteral("温度 %1℃ 低于下限 %2℃，请适当保暖").arg(st.temperature, 0, 'f', 1).arg(t.tempLow, 0, 'f', 1);
    else
        tempLine = QStringLiteral("温度 %1℃ 处于舒适区间").arg(st.temperature, 0, 'f', 1);

    // 光照
    QString lightLine;
    if (st.light < t.lightLow)
        lightLine = QStringLiteral("光照 %1 lux 低于下限 %2 lux，建议补光").arg(qRound64(st.light)).arg(qRound64(t.lightLow));
    else
        lightLine = QStringLiteral("光照 %1 lux 充足").arg(qRound64(st.light));

    // 湿度
    QString humLine;
    if (st.humidity > t.humHigh)
        humLine = QStringLiteral("湿度 %1% 超过上限 %2%，请注意通风除湿").arg(st.humidity, 0, 'f', 1).arg(t.humHigh, 0, 'f', 0);
    else if (st.humidity < t.humLow)
        humLine = QStringLiteral("湿度 %1% 低于下限 %2%，需要开启加湿").arg(st.humidity, 0, 'f', 1).arg(t.humLow, 0, 'f', 0);
    else
        humLine = QStringLiteral("湿度 %1% 处于舒适区间").arg(st.humidity, 0, 'f', 1);

    const QString dotOn = QStringLiteral("<span style='color:#2563EB; font-weight:700;'>●</span> ");
    const QString dotOk = QStringLiteral("<span style='color:#10B981; font-weight:700;'>●</span> ");
    const QString modeText = active ? QStringLiteral("<span style='color:#1D4ED8; font-weight:700;'>自动调节运行中</span>：策略引擎每 2 秒最多下发一条命令，设备应答后以遥测状态为准。")
                                    : QStringLiteral("<span style='color:#B45309; font-weight:700;'>当前为手动模式</span>：请在右侧手动控制执行器；开启本房间自动调节后由策略接管。");
    m_strategyLabel->setText(modeText + QStringLiteral("<br>") + dotOn + tempLine + QStringLiteral("<br>") + dotOn + lightLine
                             + QStringLiteral("<br>") + dotOn + humLine);
}

void RoomPage::updateControls(const DeviceInfo &info)
{
    const bool enable = canManualControl();
    const bool hasData = info.hasTelemetry;
    const TelemetrySample &s = info.latest;

    for (QPushButton *b : m_fanBtns)
        b->setEnabled(enable);
    m_lightSwitch->setEnabled(enable);
    m_brightnessSlider->setEnabled(enable);
    m_humSwitch->setEnabled(enable);

    m_updating = true;
    if (hasData) {
        m_fanGroup->setExclusive(false);
        for (QPushButton *b : m_fanBtns)
            b->setChecked(false);
        m_fanGroup->setExclusive(true);
        const int lv = qBound(0, s.actuators.fanLevel, 3);
        m_fanBtns[lv]->setChecked(true);

        m_lightSwitch->setCheckedSilent(s.actuators.lightOn);
        if (!m_brightnessSlider->isSliderDown()) {
            const int shown = s.actuators.lightOn ? s.actuators.lightBrightness : m_brightnessSlider->value();
            const bool old = m_brightnessSlider->blockSignals(true);
            if (s.actuators.lightOn)
                m_brightnessSlider->setValue(qBound(1, shown, 100));
            m_brightnessSlider->blockSignals(old);
            m_brightnessLabel->setText(QStringLiteral("%1%").arg(m_brightnessSlider->value()));
        }
        m_humSwitch->setCheckedSilent(s.actuators.humidifierOn);
    } else {
        m_fanBtns[0]->setChecked(true);
        m_lightSwitch->setCheckedSilent(false);
        m_humSwitch->setCheckedSilent(false);
    }
    m_updating = false;
}

void RoomPage::updateChart(bool fullReload)
{
    Q_UNUSED(fullReload);
    if (!m_cache) {
        m_chart->clear();
        return;
    }
    m_chart->setPoints(m_cache->points(m_room, m_metric));
}

void RoomPage::setChartMetric(const QString &metric)
{
    if (!QStringList{QStringLiteral("temperature"), QStringLiteral("humidity"), QStringLiteral("light"), QStringLiteral("co2")}
             .contains(metric))
        return;
    m_metric = metric;
    for (int i = 0; i < 4; ++i) {
        if (m_metricBtns[i]->property("metricKey").toString() == metric)
            m_metricBtns[i]->setChecked(true);
    }
    const QString name = Theme::metricTitle(metric);
    m_chartSub->setText(QStringLiteral("%1 · 近 1 分钟").arg(name));
    m_chart->setMetric(metric);
    m_chart->setThreshold(thresholdValue(metric));
    updateChart(true);
}

void RoomPage::onMetricButtonClicked()
{
    if (auto *b = qobject_cast<QPushButton *>(sender()))
        setChartMetric(b->property("metricKey").toString());
}

void RoomPage::setFeedback(const QString &state, const QString &text, const QString &sub)
{
    m_feedback->setText(text);
    m_feedback->setProperty("state", state);
    Theme::repolish(m_feedback);
    if (!sub.isEmpty())
        m_feedbackSub->setText(sub);
}

void RoomPage::showPending(const QString &cmd, const QString &paramsText)
{
    setFeedback(QStringLiteral("idle"), QStringLiteral("等待设备应答…"),
                QStringLiteral("%1 %2 已下发，等待设备 ack（超时 3000 ms）").arg(Theme::commandName(cmd), paramsText));
}

void RoomPage::onAutoSwitchToggled(bool on)
{
    if (m_updating)
        return;
    auto it = m_thresholds.find(m_room);
    if (it == m_thresholds.end())
        return;
    ThresholdRow row = it.value();
    if (row.autoEnabled == on)
        return;
    row.autoEnabled = on;
    m_thresholds.insert(m_room, row);
    refreshView();
    emit thresholdEdited(row);
}

void RoomPage::setRoomAuto(bool on)
{
    if (m_autoSwitch->isChecked() == on)
        return;
    m_autoSwitch->setChecked(on); // 触发 onAutoSwitchToggled
}

void RoomPage::onFanButtonClicked()
{
    if (m_updating)
        return;
    triggerFan(m_fanGroup->checkedId());
}

void RoomPage::triggerFan(int level)
{
    if (effectiveAuto() || !canManualControl()) {
        refreshView();
        return;
    }
    level = qBound(0, level, 3);
    const QString deviceId = m_dm->deviceIdOfRoom(m_room);
    QJsonObject params;
    params.insert(QStringLiteral("level"), level);
    const QString text = level == 0 ? QStringLiteral("关闭") : QStringLiteral("%1 档").arg(level);
    showPending(QStringLiteral("set_fan"), text);
    m_dm->sendCommand(deviceId, QStringLiteral("set_fan"), params, QStringLiteral("manual"),
                      QStringLiteral("房间监控页手动操作：风扇 → %1").arg(text));
}

void RoomPage::onLightSwitchToggled(bool on)
{
    if (m_updating)
        return;
    int brightness = m_brightnessSlider->value();
    if (on && brightness <= 0)
        brightness = 60;
    triggerLight(on, brightness);
}

void RoomPage::triggerLight(bool on, int brightness)
{
    if (effectiveAuto() || !canManualControl()) {
        refreshView();
        return;
    }
    if (brightness < 0)
        brightness = m_brightnessSlider->value();
    const QString deviceId = m_dm->deviceIdOfRoom(m_room);
    QJsonObject params;
    params.insert(QStringLiteral("on"), on);
    if (on) {
        params.insert(QStringLiteral("brightness"), qBound(1, brightness, 100));
        showPending(QStringLiteral("set_light"), QStringLiteral("开启 · 亮度 %1%").arg(qBound(1, brightness, 100)));
    } else {
        showPending(QStringLiteral("set_light"), QStringLiteral("关闭"));
    }
    m_dm->sendCommand(deviceId, QStringLiteral("set_light"), params, QStringLiteral("manual"),
                      QStringLiteral("房间监控页手动操作：灯光 → %1")
                          .arg(on ? QStringLiteral("亮度 %1%").arg(qBound(1, brightness, 100)) : QStringLiteral("关闭")));
}

void RoomPage::onBrightnessSliderMoved(int value)
{
    m_brightnessLabel->setText(QStringLiteral("%1%").arg(value));
}

void RoomPage::onBrightnessReleased()
{
    if (m_updating)
        return;
    if (!m_lightSwitch->isChecked())
        return;
    triggerLight(true, m_brightnessSlider->value());
}

void RoomPage::onHumSwitchToggled(bool on)
{
    if (m_updating)
        return;
    triggerHumidifier(on);
}

void RoomPage::triggerHumidifier(bool on)
{
    if (effectiveAuto() || !canManualControl()) {
        refreshView();
        return;
    }
    const QString deviceId = m_dm->deviceIdOfRoom(m_room);
    QJsonObject params;
    params.insert(QStringLiteral("on"), on);
    showPending(QStringLiteral("set_humidifier"), on ? QStringLiteral("开启") : QStringLiteral("关闭"));
    m_dm->sendCommand(deviceId, QStringLiteral("set_humidifier"), params, QStringLiteral("manual"),
                      QStringLiteral("房间监控页手动操作：加湿器 → %1").arg(on ? QStringLiteral("开启") : QStringLiteral("关闭")));
}

void RoomPage::onCommandResult(const CommandResult &result)
{
    if (result.room != m_room)
        return;
    const QString time = Theme::formatTime(result.ts);
    const QString source = Theme::sourceName(result.source);
    if (result.status == QLatin1String("ok")) {
        setFeedback(QStringLiteral("ok"),
                    QStringLiteral("已执行：%1").arg(result.message),
                    QStringLiteral("%1 · %2 · 往返 %3 ms · %4")
                        .arg(time, source)
                        .arg(result.latencyMs)
                        .arg(result.reason));
    } else if (result.status == QLatin1String("timeout")) {
        setFeedback(QStringLiteral("error"), QStringLiteral("应答超时：%1").arg(result.message),
                    QStringLiteral("%1 · %2 · 设备未在 3000 ms 内回复 ack").arg(time, source));
    } else {
        setFeedback(QStringLiteral("error"), QStringLiteral("执行失败：%1").arg(result.message),
                    QStringLiteral("%1 · %2 · %3").arg(time, source, result.reason));
    }
}
