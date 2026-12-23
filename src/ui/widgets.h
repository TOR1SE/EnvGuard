#pragma once

#include "core/types.h"

#include <QAbstractButton>
#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QStyledItemDelegate>

class QLabel;

// ---------------------------------------------------------------------------
// 通用自绘控件
// ---------------------------------------------------------------------------

// 环形仪表盘（温度 / 湿度 / 光照 / CO₂）
class GaugeWidget : public QWidget
{
    Q_OBJECT

public:
    GaugeWidget(const QString &title, const QString &unit, double min, double max, int decimals,
                QWidget *parent = nullptr);

    void setValue(double value);
    void clearValue();
    void setRange(double min, double max);
    void setAccent(const QColor &color);
    void setHint(const QString &hint);

    QSize sizeHint() const override { return QSize(150, 168); }
    QSize minimumSizeHint() const override { return QSize(96, 128); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QString m_unit;
    QString m_hint;
    double m_min = 0.0;
    double m_max = 100.0;
    double m_value = 0.0;
    int m_decimals = 1;
    QColor m_accent;
    bool m_hasValue = false;
};

// 胶囊拨动开关
class SwitchButton : public QAbstractButton
{
    Q_OBJECT

public:
    explicit SwitchButton(QWidget *parent = nullptr);
    QSize sizeHint() const override { return QSize(46, 26); }
    QSize minimumSizeHint() const override { return QSize(46, 26); }
    // 不发信号地同步状态（用于外部数据刷新开关显示）
    void setCheckedSilent(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// 首页房间状态卡片（可点击进入详情）
class RoomCard : public QFrame
{
    Q_OBJECT

public:
    enum class Status { Offline, Comfort, Regulating, Alarm };

    explicit RoomCard(const QString &room, QWidget *parent = nullptr);
    void setData(const DeviceInfo &info, Status status, const QString &statusText);
    void setNoDevice(const QString &room);
    QString room() const { return m_room; }

signals:
    void clicked(const QString &room);

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QString m_room;
    QLabel *m_dot = nullptr;
    QLabel *m_roomLabel = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_temp = nullptr;
    QLabel *m_tempUnit = nullptr;
    QLabel *m_metrics = nullptr;
    QLabel *m_actuators = nullptr;
    QLabel *m_update = nullptr;
};

// 顶部指标卡
class KpiCard : public QFrame
{
    Q_OBJECT

public:
    KpiCard(const QString &title, const QString &accentObjectName, const QString &sub, QWidget *parent = nullptr);
    void setValue(const QString &value);
    void setSub(const QString &sub);
    void setValueColor(const QColor &color);

private:
    QLabel *m_value = nullptr;
    QLabel *m_sub = nullptr;
};

// 表格状态徽章代理（圆角药丸）
class BadgeDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit BadgeDelegate(QObject *parent = nullptr);
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    static void colorsFor(const QString &text, QColor *bg, QColor *fg);
};

// 小工具
QLabel *makeLabel(const QString &text, const QString &objectName = QString(), QWidget *parent = nullptr);
QFrame *makeCard(QWidget *parent = nullptr);
