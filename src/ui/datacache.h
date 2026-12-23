#pragma once

#include "core/types.h"

#include <QHash>
#include <QPointF>
#include <QString>
#include <QVector>

// 界面线程内的遥测缓存：每个房间、每个指标保留最近 N 个点（x = 接收时间 ms）
class DataCache
{
public:
    static constexpr int kMaxPoints = 420;

    void append(const TelemetrySample &s)
    {
        const double x = double(s.receivedMs);
        auto &roomData = m_data[s.room];
        appendOne(roomData[QStringLiteral("temperature")], x, s.temperature);
        appendOne(roomData[QStringLiteral("humidity")], x, s.humidity);
        appendOne(roomData[QStringLiteral("light")], x, s.light);
        appendOne(roomData[QStringLiteral("co2")], x, s.co2);
    }

    QVector<QPointF> points(const QString &room, const QString &metric) const
    {
        return m_data.value(room).value(metric);
    }

    QHash<QString, QVector<QPointF>> byMetric(const QString &metric) const
    {
        QHash<QString, QVector<QPointF>> out;
        for (auto it = m_data.constBegin(); it != m_data.constEnd(); ++it)
            out.insert(it.key(), it.value().value(metric));
        return out;
    }

    void clear() { m_data.clear(); }

private:
    static void appendOne(QVector<QPointF> &vec, double x, double y)
    {
        vec.append(QPointF(x, y));
        if (vec.size() > kMaxPoints)
            vec.remove(0, vec.size() - kMaxPoints);
    }

    QHash<QString, QHash<QString, QVector<QPointF>>> m_data;
};
