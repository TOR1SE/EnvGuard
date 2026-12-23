#include "ui/widgets.h"

#include "core/protocol.h"
#include "ui/theme.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>
#include <QtMath>

// ===========================================================================
// GaugeWidget
// ===========================================================================
GaugeWidget::GaugeWidget(const QString &title, const QString &unit, double min, double max, int decimals,
                         QWidget *parent)
    : QWidget(parent)
    , m_title(title)
    , m_unit(unit)
    , m_min(min)
    , m_max(max)
    , m_decimals(decimals)
{
    setMinimumSize(96, 128);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void GaugeWidget::setValue(double value)
{
    if (m_hasValue && qFuzzyCompare(value + 1.0, m_value + 1.0) && m_hasValue)
        return;
    m_value = value;
    m_hasValue = true;
    update();
}

void GaugeWidget::clearValue()
{
    m_hasValue = false;
    update();
}

void GaugeWidget::setRange(double min, double max)
{
    m_min = min;
    m_max = max;
    update();
}

void GaugeWidget::setAccent(const QColor &color)
{
    if (m_accent == color)
        return;
    m_accent = color;
    update();
}

void GaugeWidget::setHint(const QString &hint)
{
    if (m_hint == hint)
        return;
    m_hint = hint;
    update();
}

void GaugeWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal w = width();
    const qreal h = height();

    // 标题
    QFont titleFont(QStringLiteral("Microsoft YaHei UI"));
    titleFont.setPixelSize(12);
    p.setFont(titleFont);
    p.setPen(Theme::SubText);
    p.drawText(QRectF(0, 0, w, 18), Qt::AlignHCenter | Qt::AlignVCenter, m_title);

    const qreal top = 20.0;
    const qreal bottom = 18.0;
    const qreal avail = h - top - bottom;
    const qreal s = qMin(w, avail);
    if (s < 36.0)
        return;

    const qreal cx = w / 2.0;
    const qreal cy = top + avail / 2.0;
    const qreal radius = s / 2.0 - 6.0;
    const QRectF arcRect(cx - radius, cy - radius, radius * 2.0, radius * 2.0);
    const qreal penW = qBound(6.0, s * 0.065, 10.0);

    // 底环
    QPen track(QColor(0xE9, 0xEE, 0xF6), penW, Qt::SolidLine, Qt::RoundCap);
    p.setPen(track);
    p.setBrush(Qt::NoBrush);
    p.drawArc(arcRect, 225 * 16, -270 * 16);

    // 数值弧
    double t = 0.0;
    if (m_hasValue && m_max > m_min)
        t = qBound(0.0, (m_value - m_min) / (m_max - m_min), 1.0);
    if (m_hasValue && t > 0.0) {
        QPen valuePen(m_accent.isValid() ? m_accent : Theme::Accent, penW, Qt::SolidLine, Qt::RoundCap);
        p.setPen(valuePen);
        p.drawArc(arcRect, 225 * 16, int(-270.0 * t * 16.0));
    }

    // 中心数值
    QFont valueFont(QStringLiteral("Microsoft YaHei UI"));
    valueFont.setPixelSize(qBound(17, int(s * 0.235), 27));
    valueFont.setWeight(QFont::Bold);
    p.setFont(valueFont);
    p.setPen(Theme::Text);
    const QString valueText = m_hasValue ? QString::number(m_value, 'f', m_decimals) : QStringLiteral("--");
    const qreal valueY = cy - s * 0.02;
    p.drawText(QRectF(cx - s * 0.46, valueY - s * 0.24, s * 0.92, s * 0.30), Qt::AlignCenter, valueText);

    // 单位
    QFont unitFont(QStringLiteral("Microsoft YaHei UI"));
    unitFont.setPixelSize(11);
    p.setFont(unitFont);
    p.setPen(Theme::SubText);
    p.drawText(QRectF(cx - s * 0.46, valueY + s * 0.09, s * 0.92, 18), Qt::AlignCenter, m_unit);

    // 底部提示（阈值等）
    if (!m_hint.isEmpty()) {
        QFont hintFont(QStringLiteral("Microsoft YaHei UI"));
        hintFont.setPixelSize(11);
        p.setFont(hintFont);
        p.setPen(Theme::Muted);
        p.drawText(QRectF(0, h - bottom, w, bottom), Qt::AlignHCenter | Qt::AlignVCenter, m_hint);
    }
}

// ===========================================================================
// SwitchButton
// ===========================================================================
SwitchButton::SwitchButton(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(46, 26);
    connect(this, &QAbstractButton::toggled, this, [this](bool) { update(); });
}

void SwitchButton::setCheckedSilent(bool on)
{
    const bool old = blockSignals(true);
    setChecked(on);
    blockSignals(old);
    update();
}

void SwitchButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF track(0.5, 0.5, width() - 1.0, height() - 1.0);
    const qreal radius = track.height() / 2.0;
    QColor bg = isChecked() ? Theme::Accent : QColor(0xCB, 0xD5, 0xE1);
    if (!isEnabled())
        bg.setAlpha(110);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(track, radius, radius);

    const qreal knobR = radius - 3.0;
    const qreal knobX = isChecked() ? (track.right() - radius + 0.5) : (track.left() + radius - 0.5);
    const QPointF knob(knobX, track.center().y());
    p.setBrush(QColor(0, 0, 0, 22));
    p.drawEllipse(knob + QPointF(0, 0.8), knobR, knobR);
    p.setBrush(Qt::white);
    p.drawEllipse(knob, knobR, knobR);
}

// ===========================================================================
// RoomCard
// ===========================================================================
RoomCard::RoomCard(const QString &room, QWidget *parent)
    : QFrame(parent)
    , m_room(room)
{
    setObjectName(QStringLiteral("roomCard"));
    setCursor(Qt::PointingHandCursor);
    setMinimumHeight(158);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(4);

    // 第一行：状态点 + 房间名 + 状态标签
    auto *row1 = new QHBoxLayout;
    row1->setSpacing(8);
    m_dot = new QLabel(this);
    m_dot->setFixedSize(10, 10);
    m_roomLabel = new QLabel(room, this);
    m_roomLabel->setStyleSheet(QStringLiteral("font-size:15px; font-weight:700; color:#0F172A;"));
    m_status = new QLabel(QStringLiteral("离线"), this);
    m_status->setAlignment(Qt::AlignCenter);
    row1->addWidget(m_dot);
    row1->addWidget(m_roomLabel);
    row1->addStretch(1);
    row1->addWidget(m_status);
    root->addLayout(row1);

    // 第二行：温度大数字
    auto *row2 = new QHBoxLayout;
    row2->setSpacing(4);
    m_temp = new QLabel(QStringLiteral("--"), this);
    m_temp->setStyleSheet(QStringLiteral("font-size:30px; font-weight:700; color:#0F172A;"));
    m_tempUnit = new QLabel(QStringLiteral("℃"), this);
    m_tempUnit->setStyleSheet(QStringLiteral("font-size:13px; color:#64748B; padding-bottom:5px;"));
    row2->addWidget(m_temp, 0, Qt::AlignBottom);
    row2->addWidget(m_tempUnit, 0, Qt::AlignBottom);
    row2->addStretch(1);
    root->addLayout(row2);

    // 第三行：湿度 / 光照 / CO2
    m_metrics = new QLabel(QStringLiteral("湿度 --   ·   光照 --   ·   CO₂ --"), this);
    m_metrics->setStyleSheet(QStringLiteral("font-size:12px; color:#475569;"));
    root->addWidget(m_metrics);

    // 第四行：执行器状态
    m_actuators = new QLabel(QStringLiteral("风扇 关  ·  灯光 关  ·  加湿 关"), this);
    m_actuators->setStyleSheet(QStringLiteral("font-size:12px; color:#64748B;"));
    root->addWidget(m_actuators);

    root->addStretch(1);
    m_update = new QLabel(QStringLiteral("尚未收到数据"), this);
    m_update->setStyleSheet(QStringLiteral("font-size:11px; color:#94A3B8;"));
    root->addWidget(m_update);
}

void RoomCard::setNoDevice(const QString &room)
{
    m_room = room;
    m_roomLabel->setText(room);
    m_dot->setStyleSheet(QStringLiteral("background-color:#CBD5E1; border-radius:5px;"));
    m_status->setText(QStringLiteral("离线"));
    m_status->setStyleSheet(
        QStringLiteral("background-color:#F1F5F9; color:#64748B; border-radius:9px; padding:2px 9px; font-size:11px; font-weight:600;"));
    m_temp->setText(QStringLiteral("--"));
    m_metrics->setText(QStringLiteral("湿度 --   ·   光照 --   ·   CO₂ --"));
    m_actuators->setText(QStringLiteral("风扇 关  ·  灯光 关  ·  加湿 关"));
    m_update->setText(QStringLiteral("等待设备接入"));
}

void RoomCard::setData(const DeviceInfo &info, Status status, const QString &statusText)
{
    const bool online = info.online;
    // 状态点
    QColor dot = QColor(0xCB, 0xD5, 0xE1);
    if (status == Status::Comfort)
        dot = QColor(0x10, 0xB9, 0x81);
    else if (status == Status::Regulating)
        dot = Theme::Accent;
    else if (status == Status::Alarm)
        dot = Theme::Danger;
    const bool onlineDot = online && status != Status::Offline;
    m_dot->setStyleSheet(QStringLiteral("background-color:%1; border-radius:5px;")
                             .arg((onlineDot ? dot : QColor(0xCB, 0xD5, 0xE1)).name()));

    // 状态徽标
    QString bg = QStringLiteral("#F1F5F9");
    QString fg = QStringLiteral("#64748B");
    if (status == Status::Comfort) {
        bg = QStringLiteral("#E8F8F1");
        fg = QStringLiteral("#047857");
    } else if (status == Status::Regulating) {
        bg = QStringLiteral("#EAF2FF");
        fg = QStringLiteral("#1D4ED8");
    } else if (status == Status::Alarm) {
        bg = QStringLiteral("#FEECEC");
        fg = QStringLiteral("#B91C1C");
    }
    m_status->setText(statusText);
    m_status->setStyleSheet(QStringLiteral("background-color:%1; color:%2; border-radius:9px; padding:2px 9px; "
                                           "font-size:11px; font-weight:600;")
                                .arg(bg, fg));

    if (!online || !info.hasTelemetry) {
        m_temp->setText(QStringLiteral("--"));
        m_temp->setStyleSheet(QStringLiteral("font-size:30px; font-weight:700; color:#94A3B8;"));
        m_metrics->setText(QStringLiteral("湿度 --   ·   光照 --   ·   CO₂ --"));
        m_actuators->setText(QStringLiteral("风扇 关  ·  灯光 关  ·  加湿 关"));
        m_update->setText(online ? QStringLiteral("设备在线，等待首条遥测") : QStringLiteral("设备离线"));
        return;
    }

    const TelemetrySample &s = info.latest;
    m_temp->setText(QString::number(s.temperature, 'f', 1));
    QString tempColor = QStringLiteral("#0F172A");
    if (status == Status::Alarm)
        tempColor = QStringLiteral("#B91C1C");
    m_temp->setStyleSheet(QStringLiteral("font-size:30px; font-weight:700; color:%1;").arg(tempColor));
    m_metrics->setText(QStringLiteral("湿度 %1%   ·   光照 %2 lux   ·   CO₂ %3 ppm")
                           .arg(QString::number(s.humidity, 'f', 0), QString::number(qRound64(s.light)),
                                QString::number(qRound64(s.co2))));
    const ActuatorState &a = s.actuators;
    const QString fan = a.fanLevel > 0 ? QStringLiteral("风扇 %1 档").arg(a.fanLevel) : QStringLiteral("风扇 关");
    const QString light = a.lightOn ? QStringLiteral("灯光 %1%").arg(a.lightBrightness) : QStringLiteral("灯光 关");
    const QString hum = a.humidifierOn ? QStringLiteral("加湿 开") : QStringLiteral("加湿 关");
    m_actuators->setText(QStringLiteral("%1  ·  %2  ·  %3").arg(fan, light, hum));
    m_update->setText(QStringLiteral("%1 更新  ·  点击查看详情 →").arg(Theme::formatTime(s.receivedMs)));
}

void RoomCard::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
        emit clicked(m_room);
    QFrame::mouseReleaseEvent(event);
}

// ===========================================================================
// KpiCard
// ===========================================================================
KpiCard::KpiCard(const QString &title, const QString &accentObjectName, const QString &sub, QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("kpiCard"));
    setMinimumHeight(96);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    auto *accent = new QLabel(this);
    accent->setObjectName(accentObjectName);
    accent->setFixedSize(4, 46);
    root->addWidget(accent);

    auto *col = new QVBoxLayout;
    col->setSpacing(1);
    auto *titleLabel = makeLabel(title, QStringLiteral("kpiTitle"), this);
    m_value = makeLabel(QStringLiteral("--"), QStringLiteral("kpiValue"), this);
    m_sub = makeLabel(sub, QStringLiteral("kpiSub"), this);
    col->addWidget(titleLabel);
    col->addWidget(m_value);
    col->addWidget(m_sub);
    root->addLayout(col, 1);
}

void KpiCard::setValue(const QString &value)
{
    m_value->setText(value);
}

void KpiCard::setSub(const QString &sub)
{
    m_sub->setText(sub);
}

void KpiCard::setValueColor(const QColor &color)
{
    m_value->setStyleSheet(QStringLiteral("font-size:26px; font-weight:700; color:%1;").arg(color.name()));
}

// ===========================================================================
// BadgeDelegate
// ===========================================================================
BadgeDelegate::BadgeDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void BadgeDelegate::colorsFor(const QString &text, QColor *bg, QColor *fg)
{
    if (text == QLatin1String("严重") || text == QLatin1String("未确认") || text == QLatin1String("执行失败")) {
        *bg = QColor(0xFE, 0xEC, 0xEC);
        *fg = QColor(0xB9, 0x1C, 0x1C);
    } else if (text == QLatin1String("警告") || text == QLatin1String("应答超时")) {
        *bg = QColor(0xFF, 0xF4, 0xE5);
        *fg = QColor(0xB4, 0x53, 0x09);
    } else if (text == QLatin1String("已恢复") || text == QLatin1String("已执行")) {
        *bg = QColor(0xE8, 0xF8, 0xF1);
        *fg = QColor(0x04, 0x78, 0x57);
    } else if (text == QLatin1String("已确认")) {
        *bg = QColor(0xE0, 0xED, 0xFF);
        *fg = QColor(0x1D, 0x4E, 0xD8);
    } else if (text == QLatin1String("自动策略") || text == QLatin1String("自动")) {
        *bg = QColor(0xED, 0xE9, 0xFE);
        *fg = QColor(0x6D, 0x28, 0xD9);
    } else {
        *bg = QColor(0xF1, 0xF5, 0xF9);
        *fg = QColor(0x47, 0x55, 0x69);
    }
}

void BadgeDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    const bool selected = option.state & QStyle::State_Selected;
    painter->fillRect(option.rect, selected ? QColor(0xEA, 0xF2, 0xFF) : QColor(0xFF, 0xFF, 0xFF));
    painter->setPen(QColor(0xF1, 0xF4, 0xF9));
    painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());

    const QString text = index.data(Qt::DisplayRole).toString();
    if (!text.isEmpty()) {
        QFont f = option.font;
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        painter->setFont(f);
        const QFontMetrics fm(f);
        const int tw = fm.horizontalAdvance(text);
        const int w = tw + 20;
        const int h = 22;
        const QRect pill(option.rect.left() + 10, option.rect.top() + (option.rect.height() - h) / 2, w, h);
        QColor bg, fg;
        colorsFor(text, &bg, &fg);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(bg);
        painter->drawRoundedRect(QRectF(pill), 11, 11);
        painter->setPen(fg);
        painter->drawText(pill, Qt::AlignCenter, text);
    }
    painter->restore();
}

QSize BadgeDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    s.setWidth(qMax(s.width(), 96));
    return s;
}

// ===========================================================================
// 小工具
// ===========================================================================
QLabel *makeLabel(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    if (!objectName.isEmpty())
        l->setObjectName(objectName);
    return l;
}

QFrame *makeCard(QWidget *parent)
{
    auto *f = new QFrame(parent);
    f->setObjectName(QStringLiteral("card"));
    return f;
}
