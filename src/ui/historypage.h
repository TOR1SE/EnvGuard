#pragma once

#include "core/types.h"

#include <QAbstractTableModel>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTableView;
class QTimer;

// 环境采样历史表模型
class TelemetryModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { ColTime = 0, ColRoom, ColTemp, ColHum, ColLight, ColCo2, ColCount };
    explicit TelemetryModel(QObject *parent = nullptr);
    void setRows(const QVector<TelemetryRow> &rows, int total);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QVector<TelemetryRow> m_rows;
};

// 控制指令历史表模型
class CommandsModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        ColTime = 0,
        ColRoom,
        ColCmd,
        ColParams,
        ColSource,
        ColStatus,
        ColLatency,
        ColReason,
        ColMessage,
        ColCount
    };
    explicit CommandsModel(QObject *parent = nullptr);
    void setRows(const QVector<CommandRow> &rows, int total);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QVector<CommandRow> m_rows;
};

// 历史数据页：环境采样 / 控制记录查询、筛选与 CSV 导出
class HistoryPage : public QWidget
{
    Q_OBJECT

public:
    explicit HistoryPage(QWidget *parent = nullptr);

public slots:
    void setTelemetryRows(const QVector<TelemetryRow> &rows, int total);
    void setCommandRows(const QVector<CommandRow> &rows, int total);

    Q_INVOKABLE void setTab(int index);
    Q_INVOKABLE void refresh();

signals:
    void telemetryQueryRequested(const QString &room, qint64 fromMs, int limit);
    void commandsQueryRequested(const QString &room, qint64 fromMs, int limit);
    void telemetryExportRequested(const QString &room, qint64 fromMs, const QString &path);
    void commandsExportRequested(const QString &room, qint64 fromMs, const QString &path);
    void notice(const QString &text, bool error);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private slots:
    void onTabClicked(int index);
    void onExportClicked();

private:
    qint64 fromMs() const;
    QString roomFilter() const;
    void updateFoot(int total, int shown);

    QPushButton *m_tabBtns[2] = {nullptr, nullptr};
    QComboBox *m_roomCombo = nullptr;
    QComboBox *m_rangeCombo = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTableView *m_teleTable = nullptr;
    QTableView *m_cmdTable = nullptr;
    TelemetryModel *m_teleModel = nullptr;
    CommandsModel *m_cmdModel = nullptr;
    QLabel *m_footLabel = nullptr;
    QLabel *m_teleCount = nullptr;
    QLabel *m_cmdCount = nullptr;
    QTimer *m_timer = nullptr;
    int m_tab = 0;
    int m_teleTotal = 0;
    int m_teleShown = 0;
    int m_cmdTotal = 0;
    int m_cmdShown = 0;
};
