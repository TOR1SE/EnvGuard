#include "ui/charts.h"

#include "ui/theme.h"

#include <QDateTime>
#include <QFont>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QtMath>
#include <cmath>

namespace {

QFont chartFont(int px, bool bold = false)
{
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(px);
    if (bold)
        f.setWeight(QFont::DemiBold);
    return f;
}

double niceStep(double raw)
{
    if (raw <= 0.0)
        return 1.0;
    const double exp10 = std::floor(std::log10(raw));
    const double f = raw / std::pow(10.0, exp10);
    double nf = 10.0;
    if (f <= 1.0)
        nf = 1.0;
    else if (f <= 2.0)
        nf = 2.0;
    else if (f <= 2.5)
        nf = 2.5;
    else if (f <= 5.0)
        nf = 5.0;
    return nf * std::pow(10.0, exp10);
}

void styleChart(QChart *chart)
{
    chart->legend()->hide();
    chart->setMargins(QMargins(6, 6, 10, 2));
    chart->setBackgroundVisible(false);
    chart->setPlotAreaBackgroundVisible(false);
    chart->setAnimationOptions(QChart::NoAnimation);
}

void styleDateTimeAxis(QDateTimeAxis *axis)
{
    axis->setFormat(QStringLiteral("HH:mm:ss"));
    axis->setTickCount(5);
    axis->setLabelsFont(chartFont(10));
    axis->setLabelsColor(Theme::SubText);
    axis->setLinePenColor(QColor(0xDD, 0xE4, 0xEF));
    axis->setGridLineVisible(false);
    axis->setMinorGridLineVisible(false);
}

void styleValueAxis(QValueAxis *axis)
{
    axis->setTickCount(5);
    axis->setLabelsFont(chartFont(10));
    axis->setLabelsColor(Theme::SubText);
    axis->setLinePenColor(QColor(0xDD, 0xE4, 0xEF));
    axis->setGridLinePen(QPen(QColor(0xED, 0xF1, 0xF7), 1.0));
    axis->setMinorGridLineVisible(false);
}

double minSpanFor(const QString &metric)
{
    if (metric == QLatin1String("temperature"))
        return 4.0;
    if (metric == QLatin1String("humidity"))
        return 12.0;
    if (metric == QLatin1String("light"))
        return 160.0;
    if (metric == QLatin1String("co2"))
        return 200.0;
    return 10.0;
}

} // namespace

// ===========================================================================
// MetricChart
// ===========================================================================
MetricChart::MetricChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(196);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_chart = new QChart;
    styleChart(m_chart);

    m_axisX = new QDateTimeAxis;
    styleDateTimeAxis(m_axisX);
    m_axisY = new QValueAxis;
    styleValueAxis(m_axisY);
    m_chart->addAxis(m_axisX, Qt::AlignBottom);
    m_chart->addAxis(m_axisY, Qt::AlignLeft);

    m_line = new QLineSeries;
    m_area = new QAreaSeries(m_line);
    m_area->setPointLabelsVisible(false);
    m_chart->addSeries(m_area);
    m_area->attachAxis(m_axisX);
    m_area->attachAxis(m_axisY);

    m_thresholdSeries = new QLineSeries;
    m_thresholdSeries->setPen(QPen(QColor(0xEF, 0x44, 0x44, 150), 1.4, Qt::DashLine));
    m_thresholdSeries->setVisible(false);
    m_chart->addSeries(m_thresholdSeries);
    m_thresholdSeries->attachAxis(m_axisX);
    m_thresholdSeries->attachAxis(m_axisY);

    m_view = new QChartView(m_chart, this);
    m_view->setRenderHint(QPainter::Antialiasing, true);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setStyleSheet(QStringLiteral("QChartView { background: transparent; border: none; }"));
    m_view->setBackgroundBrush(Qt::NoBrush);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(m_view);

    m_empty = new QLabel(QStringLiteral("等待设备上报数据…"), m_view);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet(QStringLiteral("color: #94A3B8; font-size: 12px; background: transparent;"));
    m_empty->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(now - m_windowMs), QDateTime::fromMSecsSinceEpoch(now));
    m_axisY->setRange(0, 10);
    setMetric(QStringLiteral("temperature"));
}

void MetricChart::setMetric(const QString &metric)
{
    m_metric = metric;
    const QColor accent = Theme::metricColor(metric);
    m_area->setPen(QPen(accent, 2.2));
    QLinearGradient g(QPointF(0, 0), QPointF(0, 1));
    g.setCoordinateMode(QGradient::ObjectBoundingMode);
    QColor top = accent;
    top.setAlpha(90);
    QColor bottom = accent;
    bottom.setAlpha(6);
    g.setColorAt(0.0, top);
    g.setColorAt(1.0, bottom);
    m_area->setBrush(g);
    m_axisY->setLabelFormat(Theme::metricDecimals(metric) == 0 ? QStringLiteral("%.0f") : QStringLiteral("%.1f"));
    updateChart();
}

void MetricChart::setThreshold(double value)
{
    m_thresholdValue = value;
    updateChart();
}

void MetricChart::setWindowSec(int seconds)
{
    m_windowMs = qint64(seconds) * 1000;
    updateChart();
}

void MetricChart::setPoints(const QVector<QPointF> &points)
{
    m_points = points;
    updateChart();
}

void MetricChart::clear()
{
    m_points.clear();
    updateChart();
}

void MetricChart::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_empty) {
        m_empty->setGeometry(m_view->rect());
        m_empty->raise();
    }
}

void MetricChart::updateChart()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 startMs = now - m_windowMs;
    const qint64 endMs = now;

    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(startMs), QDateTime::fromMSecsSinceEpoch(endMs));

    QVector<QPointF> visible;
    visible.reserve(m_points.size());
    for (const QPointF &pt : m_points) {
        const qint64 x = qint64(pt.x());
        if (x >= startMs && x <= endMs + 1000)
            visible.append(pt);
    }

    if (visible.isEmpty()) {
        m_line->clear();
        m_thresholdSeries->setVisible(false);
        m_empty->setGeometry(m_view->rect());
        m_empty->raise();
        m_empty->show();
        m_axisY->setRange(0.0, 10.0);
        return;
    }
    m_empty->hide();

    double lo = visible.first().y();
    double hi = lo;
    for (const QPointF &pt : visible) {
        lo = qMin(lo, pt.y());
        hi = qMax(hi, pt.y());
    }
    if (m_thresholdValue > 0.0) {
        lo = qMin(lo, m_thresholdValue);
        hi = qMax(hi, m_thresholdValue);
    }

    double span = hi - lo;
    const double minSpan = minSpanFor(m_metric);
    if (span < minSpan) {
        const double mid = (lo + hi) / 2.0;
        lo = mid - minSpan / 2.0;
        hi = mid + minSpan / 2.0;
        span = minSpan;
    }
    const double pad = span * 0.14;
    lo = qMax(0.0, lo - pad);
    hi += pad;

    const double step = niceStep((hi - lo) / 4.0);
    lo = std::floor(lo / step) * step;
    hi = std::ceil(hi / step) * step;
    if (lo < 0.0)
        lo = 0.0;
    if (hi <= lo)
        hi = lo + step;
    m_axisY->setRange(lo, hi);

    m_line->replace(visible);
    if (m_thresholdValue > 0.0) {
        m_thresholdSeries->replace(QVector<QPointF>{QPointF(double(startMs), m_thresholdValue),
                                                    QPointF(double(endMs), m_thresholdValue)});
        m_thresholdSeries->setVisible(true);
    } else {
        m_thresholdSeries->setVisible(false);
    }
}

// ===========================================================================
// MultiRoomChart
// ===========================================================================
MultiRoomChart::MultiRoomChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(196);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_chart = new QChart;
    m_chart->setMargins(QMargins(6, 6, 10, 0));
    m_chart->setBackgroundVisible(false);
    m_chart->setPlotAreaBackgroundVisible(false);
    m_chart->setAnimationOptions(QChart::NoAnimation);
    m_chart->legend()->setVisible(true);
    m_chart->legend()->setAlignment(Qt::AlignBottom);
    m_chart->legend()->setFont(chartFont(11));
    m_chart->legend()->setLabelColor(Theme::SubText);

    m_axisX = new QDateTimeAxis;
    styleDateTimeAxis(m_axisX);
    m_axisY = new QValueAxis;
    styleValueAxis(m_axisY);
    m_axisY->setLabelFormat(QStringLiteral("%.0f"));
    m_axisY->setRange(16, 36);
    m_chart->addAxis(m_axisX, Qt::AlignBottom);
    m_chart->addAxis(m_axisY, Qt::AlignLeft);

    m_view = new QChartView(m_chart, this);
    m_view->setRenderHint(QPainter::Antialiasing, true);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setStyleSheet(QStringLiteral("QChartView { background: transparent; border: none; }"));
    m_view->setBackgroundBrush(Qt::NoBrush);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(m_view);

    // 预先按固定顺序创建各房间曲线，保证图例顺序稳定
    const QStringList preferred{QStringLiteral("客厅"), QStringLiteral("主卧"), QStringLiteral("书房"), QStringLiteral("厨房")};
    for (const QString &room : preferred) {
        auto *series = new QLineSeries;
        series->setName(room);
        series->setPen(QPen(Theme::roomColor(room), 2.2));
        m_chart->addSeries(series);
        series->attachAxis(m_axisX);
        series->attachAxis(m_axisY);
        m_series.insert(room, series);
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(now - m_windowMs), QDateTime::fromMSecsSinceEpoch(now));
}

void MultiRoomChart::setSeries(const QHash<QString, QVector<QPointF>> &tempByRoom)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 startMs = now - m_windowMs;
    const qint64 endMs = now;
    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(startMs), QDateTime::fromMSecsSinceEpoch(endMs));

    // 固定房间显示顺序，避免图例顺序随哈希跳动
    const QStringList preferred{QStringLiteral("客厅"), QStringLiteral("主卧"), QStringLiteral("书房"), QStringLiteral("厨房")};
    QStringList rooms;
    for (const QString &r : preferred) {
        if (tempByRoom.contains(r))
            rooms << r;
    }
    for (auto it = tempByRoom.constBegin(); it != tempByRoom.constEnd(); ++it) {
        if (!rooms.contains(it.key()))
            rooms << it.key();
    }

    bool any = false;
    double lo = 1e9, hi = -1e9;
    for (const QString &room : rooms) {
        QLineSeries *series = m_series.value(room, nullptr);
        if (!series) {
            series = new QLineSeries;
            series->setName(room);
            series->setPen(QPen(Theme::roomColor(room), 2.2));
            m_chart->addSeries(series);
            series->attachAxis(m_axisX);
            series->attachAxis(m_axisY);
            m_series.insert(room, series);
        }
        QVector<QPointF> visible;
        const QVector<QPointF> &all = tempByRoom.value(room);
        for (const QPointF &pt : all) {
            const qint64 x = qint64(pt.x());
            if (x >= startMs && x <= endMs + 1000) {
                visible.append(pt);
                lo = qMin(lo, pt.y());
                hi = qMax(hi, pt.y());
            }
        }
        series->replace(visible);
        if (!visible.isEmpty())
            any = true;
    }
    // 房间数据被移除时清空旧曲线
    for (auto it = m_series.begin(); it != m_series.end(); ++it) {
        if (!rooms.contains(it.key()))
            it.value()->clear();
    }

    if (!any) {
        m_axisY->setRange(16, 36);
        return;
    }
    double span = hi - lo;
    if (span < 4.0) {
        const double mid = (lo + hi) / 2.0;
        lo = mid - 2.0;
        hi = mid + 2.0;
        span = 4.0;
    }
    const double pad = span * 0.16;
    lo -= pad;
    hi += pad;
    const double step = niceStep((hi - lo) / 4.0);
    lo = std::floor(lo / step) * step;
    hi = std::ceil(hi / step) * step;
    if (hi <= lo)
        hi = lo + step;
    m_axisY->setRange(lo, hi);
}
