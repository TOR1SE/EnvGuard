#pragma once

#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QDateTimeAxis>
#include <QtCharts/QLineSeries>
#include <QtCharts/QAreaSeries>
#include <QtCharts/QValueAxis>

class QLabel;

// 单指标实时面积图（房间详情用）：最近 N 秒曲线 + 阈值虚线
class MetricChart : public QWidget
{
    Q_OBJECT

public:
    explicit MetricChart(QWidget *parent = nullptr);

    void setMetric(const QString &metric);
    void setThreshold(double value);
    void setWindowSec(int seconds);
    void setPoints(const QVector<QPointF> &points); // x = 毫秒时间戳
    void clear();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateChart();

    QString m_metric = QStringLiteral("temperature");
    QChart *m_chart = nullptr;
    QChartView *m_view = nullptr;
    QLabel *m_empty = nullptr;
    QLineSeries *m_line = nullptr;
    QAreaSeries *m_area = nullptr;
    QLineSeries *m_thresholdSeries = nullptr;
    QDateTimeAxis *m_axisX = nullptr;
    QValueAxis *m_axisY = nullptr;
    QVector<QPointF> m_points;
    double m_thresholdValue = 0.0;
    qint64 m_windowMs = 180000;
};

// 多房间温度对比折线图（首页用）
class MultiRoomChart : public QWidget
{
    Q_OBJECT

public:
    explicit MultiRoomChart(QWidget *parent = nullptr);
    void setSeries(const QHash<QString, QVector<QPointF>> &tempByRoom);

private:
    QChart *m_chart = nullptr;
    QChartView *m_view = nullptr;
    QDateTimeAxis *m_axisX = nullptr;
    QValueAxis *m_axisY = nullptr;
    QHash<QString, QLineSeries *> m_series;
    qint64 m_windowMs = 180000;
};
