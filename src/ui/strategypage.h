#pragma once

#include "core/types.h"

#include <QAbstractTableModel>
#include <QStyledItemDelegate>
#include <QVector>
#include <QWidget>

class QLabel;
class QTableView;
class SwitchButton;

// 阈值配置表模型（可编辑：自动开关 + 6 项数值阈值，带合法性校验）
class ThresholdModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        ColRoom = 0,
        ColAuto,
        ColTempHigh,
        ColTempLow,
        ColHumHigh,
        ColHumLow,
        ColLightLow,
        ColCo2High,
        ColCount
    };

    explicit ThresholdModel(QObject *parent = nullptr);

    void setRows(const QVector<ThresholdRow> &rows);
    QVector<ThresholdRow> rows() const { return m_rows; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

signals:
    void thresholdEdited(const ThresholdRow &row);
    void editRejected(const QString &reason);

private:
    QVector<ThresholdRow> m_rows;
};

// 数值单元格的 SpinBox 编辑代理
class ThresholdDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit ThresholdDelegate(QObject *parent = nullptr);
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override;
};

// 阈值与策略页
class StrategyPage : public QWidget
{
    Q_OBJECT

public:
    explicit StrategyPage(QWidget *parent = nullptr);

public slots:
    void setThresholds(const QVector<ThresholdRow> &rows);
    void setMasterAuto(bool on);

signals:
    void thresholdEdited(const ThresholdRow &row);
    void masterAutoRequested(bool on);
    void notice(const QString &text, bool error);

private slots:
    void onMasterToggled(bool on);
    void onModelEdited(const ThresholdRow &row);
    void onEditRejected(const QString &reason);

private:
    ThresholdModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    SwitchButton *m_masterSwitch = nullptr;
    QLabel *m_masterTag = nullptr;
    QLabel *m_footCount = nullptr;
    bool m_updating = false;
};
