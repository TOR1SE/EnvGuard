#pragma once

#include "core/types.h"

#include <QAbstractTableModel>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QTableView;

// 告警记录表模型
class AlarmModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        ColTime = 0,
        ColRoom,
        ColMetric,
        ColKind,
        ColLevel,
        ColValue,
        ColThreshold,
        ColStatus,
        ColMessage,
        ColCount
    };

    explicit AlarmModel(QObject *parent = nullptr);
    void setRows(const QVector<AlarmRow> &rows);
    const AlarmRow &alarmAt(int row) const { return m_rows.at(row); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QVector<AlarmRow> m_rows;
};

// 告警中心页：筛选、实时列表、确认与导出
class AlarmPage : public QWidget
{
    Q_OBJECT

public:
    explicit AlarmPage(QWidget *parent = nullptr);

    void setRooms(const QStringList &rooms);

public slots:
    void setAlarms(const QVector<AlarmRow> &rows);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void ackSelected();
    Q_INVOKABLE void ackAll();
    Q_INVOKABLE void ackFirstActive();
    Q_INVOKABLE void setStatusFilter(int statusFilter);

signals:
    void alarmsQueryRequested(int statusFilter, const QString &room, int levelFilter);
    void ackRequested(qint64 id);
    void ackAllRequested();
    void exportRequested(const QString &path);
    void notice(const QString &text, bool error);

private slots:
    void onExportClicked();

private:
    int statusFilterValue() const;
    int levelFilterValue() const;
    QString roomFilterValue() const;

    AlarmModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    QComboBox *m_roomCombo = nullptr;
    QComboBox *m_statusCombo = nullptr;
    QComboBox *m_levelCombo = nullptr;
    QLabel *m_countLabel = nullptr;
};
