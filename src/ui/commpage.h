#pragma once

#include "core/types.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QTableView;
class SwitchButton;

// 通信日志模型（环形缓存：最多保留最近 N 条，暂停时暂存待显示帧）
class CommLogModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { ColTime = 0, ColDir, ColDevice, ColType, ColSummary, ColCount };
    enum Roles { DirectionRole = Qt::UserRole + 1, TypeRole, RawRole, ErrorRole, TimeMsRole };

    explicit CommLogModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    void appendFrame(const LogFrame &frame);
    void clearFrames();
    void setPaused(bool paused);
    bool isPaused() const { return m_paused; }
    int frameCount() const { return m_frames.size(); }
    int pendingCount() const { return m_pending.size(); }
    const LogFrame &frameAt(int row) const { return m_frames.at(row); }

private:
    void appendToModel(const LogFrame &frame);
    QVector<LogFrame> m_frames;
    QVector<LogFrame> m_pending;
    bool m_paused = false;
    int m_maxFrames = 1500;
};

// 方向 / 类型筛选代理
class CommFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit CommFilterProxy(QObject *parent = nullptr);
    void setDirectionFilter(const QString &dir);
    void setTypeFilter(const QString &type);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_dir;
    QString m_type;
};

// 通信日志页：实时报文表格 + 原始 JSON 查看
class CommPage : public QWidget
{
    Q_OBJECT

public:
    explicit CommPage(QWidget *parent = nullptr);

public slots:
    void appendFrame(const LogFrame &frame);

    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void setPaused(bool paused);
    Q_INVOKABLE void selectFirstOfType(const QString &type);
    Q_INVOKABLE void setDirectionFilter(int index);

private slots:
    void onCurrentRowChanged(const QModelIndex &current);
    void onFilterChanged();
    void onPauseToggled(bool paused);

private:
    void updateCount();
    void showRawForProxyIndex(const QModelIndex &proxyIndex);

    CommLogModel *m_model = nullptr;
    CommFilterProxy *m_proxy = nullptr;
    QTableView *m_table = nullptr;
    QPlainTextEdit *m_raw = nullptr;
    QComboBox *m_dirCombo = nullptr;
    QComboBox *m_typeCombo = nullptr;
    SwitchButton *m_pauseSwitch = nullptr;
    QLabel *m_pauseLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_rawTitle = nullptr;
};
