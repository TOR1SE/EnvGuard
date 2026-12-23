#include "ui/theme.h"

#include "core/protocol.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QFont>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <QWidget>

namespace Theme {

QColor roomColor(const QString &room)
{
    if (room == QLatin1String("客厅"))
        return Accent;
    if (room == QLatin1String("主卧"))
        return Purple;
    if (room == QLatin1String("书房"))
        return Teal;
    if (room == QLatin1String("厨房"))
        return Warning;
    return SubText;
}

QColor metricColor(const QString &metric)
{
    if (metric == QLatin1String("temperature"))
        return QColor(0xF9, 0x73, 0x16);
    if (metric == QLatin1String("humidity"))
        return QColor(0x3B, 0x82, 0xF6);
    if (metric == QLatin1String("light"))
        return QColor(0xE8, 0xA3, 0x0A);
    if (metric == QLatin1String("co2"))
        return QColor(0x8B, 0x5C, 0xF6);
    return Accent;
}

QString metricUnit(const QString &metric)
{
    if (metric == QLatin1String("temperature"))
        return QStringLiteral("℃");
    if (metric == QLatin1String("humidity"))
        return QStringLiteral("%");
    if (metric == QLatin1String("light"))
        return QStringLiteral("lux");
    if (metric == QLatin1String("co2"))
        return QStringLiteral("ppm");
    return QString();
}

int metricDecimals(const QString &metric)
{
    if (metric == QLatin1String("temperature") || metric == QLatin1String("humidity"))
        return 1;
    return 0;
}

QString metricTitle(const QString &metric)
{
    if (metric == QLatin1String("temperature"))
        return QStringLiteral("温度");
    if (metric == QLatin1String("humidity"))
        return QStringLiteral("湿度");
    if (metric == QLatin1String("light"))
        return QStringLiteral("光照");
    if (metric == QLatin1String("co2"))
        return QStringLiteral("CO₂ 浓度");
    return metric;
}

QString commandName(const QString &cmd)
{
    if (cmd == QLatin1String("set_fan"))
        return QStringLiteral("风扇");
    if (cmd == QLatin1String("set_light"))
        return QStringLiteral("灯光");
    if (cmd == QLatin1String("set_humidifier"))
        return QStringLiteral("加湿器");
    if (cmd == QLatin1String("ping"))
        return QStringLiteral("心跳探测");
    return cmd;
}

QString commandParamsText(const QString &cmd, const QString &paramsJson)
{
    const QJsonObject o = QJsonDocument::fromJson(paramsJson.toUtf8()).object();
    if (cmd == QLatin1String("set_fan")) {
        const int lv = o.value(QStringLiteral("level")).toInt();
        return lv == 0 ? QStringLiteral("关闭") : QStringLiteral("%1 档").arg(lv);
    }
    if (cmd == QLatin1String("set_light")) {
        if (!o.value(QStringLiteral("on")).toBool())
            return QStringLiteral("关闭");
        return QStringLiteral("开启 · 亮度 %1%").arg(o.value(QStringLiteral("brightness")).toInt());
    }
    if (cmd == QLatin1String("set_humidifier"))
        return o.value(QStringLiteral("on")).toBool() ? QStringLiteral("开启") : QStringLiteral("关闭");
    return paramsJson;
}

QString statusName(const QString &status)
{
    if (status == QLatin1String("ok"))
        return QStringLiteral("已执行");
    if (status == QLatin1String("failed"))
        return QStringLiteral("执行失败");
    if (status == QLatin1String("timeout"))
        return QStringLiteral("应答超时");
    if (status == QLatin1String("pending"))
        return QStringLiteral("等待应答");
    if (status == QLatin1String("active"))
        return QStringLiteral("未确认");
    if (status == QLatin1String("acked"))
        return QStringLiteral("已确认");
    if (status == QLatin1String("resolved"))
        return QStringLiteral("已恢复");
    return status;
}

QString sourceName(const QString &source)
{
    if (source == QLatin1String("auto"))
        return QStringLiteral("自动策略");
    if (source == QLatin1String("manual"))
        return QStringLiteral("手动");
    return source;
}

QIcon appIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r(0.5, 0.5, size - 1.0, size - 1.0);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0.0, QColor(0x3B, 0x82, 0xF6));
    g.setColorAt(1.0, QColor(0x1D, 0x4E, 0xD8));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(r, size * 0.24, size * 0.24);

    // 白色小房子 + 温湿度圆点
    const qreal s = size;
    QPainterPath roof;
    roof.moveTo(s * 0.22, s * 0.48);
    roof.lineTo(s * 0.50, s * 0.22);
    roof.lineTo(s * 0.78, s * 0.48);
    QPen pen(Qt::white, qMax(1.4, s * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(roof);

    QPainterPath body;
    body.moveTo(s * 0.32, s * 0.46);
    body.lineTo(s * 0.32, s * 0.74);
    body.lineTo(s * 0.68, s * 0.74);
    body.lineTo(s * 0.68, s * 0.46);
    p.drawPath(body);

    // 内部叶子/传感器点缀
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x7D, 0xF5, 0xC8));
    p.drawEllipse(QPointF(s * 0.50, s * 0.60), s * 0.075, s * 0.075);

    p.end();
    return QIcon(pm);
}

void apply(QApplication &app)
{
    app.setStyle(QStringLiteral("Fusion"));
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(13);
    app.setFont(font);
    QFile f(QStringLiteral(":/style/app.qss"));
    if (f.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(f.readAll()));
    app.setWindowIcon(appIcon(64));
}

QString formatTime(qint64 ms, const QString &format)
{
    return QDateTime::fromMSecsSinceEpoch(ms).toString(format);
}

void repolish(QWidget *w)
{
    if (!w)
        return;
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}

} // namespace Theme
