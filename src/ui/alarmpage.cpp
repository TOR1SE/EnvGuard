#include "ui/alarmpage.h"

#include "core/protocol.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableView>
#include <QVBoxLayout>
#include <cmath>

// ===========================================================================
// AlarmModel
// ===========================================================================
AlarmModel::AlarmModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void AlarmModel::setRows(const QVector<AlarmRow> &rows)
{
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int AlarmModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int AlarmModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant AlarmModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:
        return QStringLiteral("时间");
    case ColRoom:
        return QStringLiteral("房间");
    case ColMetric:
        return QStringLiteral("指标");
    case ColKind:
        return QStringLiteral("类型");
    case ColLevel:
        return QStringLiteral("级别");
    case ColValue:
        return QStringLiteral("实时值");
    case ColThreshold:
        return QStringLiteral("阈值");
    case ColStatus:
        return QStringLiteral("状态");
    case ColMessage:
        return QStringLiteral("说明");
    default:
        return QVariant();
    }
}

QVariant AlarmModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const AlarmRow &a = m_rows.at(index.row());
    const int col = index.column();
    const int dec = Theme::metricDecimals(a.metric);
    const QString unit = Theme::metricUnit(a.metric);

    if (role == Qt::DisplayRole) {
        switch (col) {
        case ColTime:
            return Theme::formatTime(a.ts, QStringLiteral("MM-dd HH:mm:ss"));
        case ColRoom:
            return a.room;
        case ColMetric:
            return Protocol::metricDisplayName(a.metric);
        case ColKind:
            return a.kind == QLatin1String("high") ? QStringLiteral("超上限") : QStringLiteral("低于下限");
        case ColLevel:
            return a.level == QLatin1String("critical") ? QStringLiteral("严重") : QStringLiteral("警告");
        case ColValue:
            return QStringLiteral("%1 %2").arg(a.value, 0, 'f', dec).arg(unit);
        case ColThreshold:
            return QStringLiteral("%1 %2").arg(a.threshold, 0, 'f', dec).arg(unit);
        case ColStatus:
            return Theme::statusName(a.status);
        case ColMessage:
            return a.message;
        default:
            return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        if (col == ColMessage || col == ColTime)
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        return int(Qt::AlignCenter);
    }
    if (role == Qt::ForegroundRole && a.status == QLatin1String("resolved")) {
        if (col != ColLevel && col != ColStatus)
            return QColor(0x94, 0xA3, 0xB8);
    }
    if (role == Qt::ToolTipRole) {
        return QStringLiteral("告警 #%1 · 设备 %2\n触发时间：%3\n说明：%4")
            .arg(a.id)
            .arg(a.deviceId, Theme::formatTime(a.ts, QStringLiteral("yyyy-MM-dd HH:mm:ss")), a.message);
    }
    return QVariant();
}

// ===========================================================================
// AlarmPage
// ===========================================================================
AlarmPage::AlarmPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---------------- 筛选与操作栏 ----------------
    auto *filterCard = makeCard(this);
    auto *filterLay = new QHBoxLayout(filterCard);
    filterLay->setContentsMargins(16, 10, 16, 10);
    filterLay->setSpacing(8);

    filterLay->addWidget(makeLabel(QStringLiteral("房间"), QStringLiteral("hintLabel"), filterCard));
    m_roomCombo = new QComboBox(filterCard);
    m_roomCombo->setFixedHeight(34);
    m_roomCombo->setMinimumWidth(96);
    m_roomCombo->addItem(QStringLiteral("全部房间"), QString());
    filterLay->addWidget(m_roomCombo);

    filterLay->addWidget(makeLabel(QStringLiteral("状态"), QStringLiteral("hintLabel"), filterCard));
    m_statusCombo = new QComboBox(filterCard);
    m_statusCombo->setFixedHeight(34);
    m_statusCombo->setMinimumWidth(150);
    m_statusCombo->addItem(QStringLiteral("全部状态"), 0);
    m_statusCombo->addItem(QStringLiteral("活动告警（未恢复）"), 1);
    m_statusCombo->addItem(QStringLiteral("未确认"), 2);
    m_statusCombo->addItem(QStringLiteral("已确认"), 3);
    m_statusCombo->addItem(QStringLiteral("已恢复"), 4);
    filterLay->addWidget(m_statusCombo);

    filterLay->addWidget(makeLabel(QStringLiteral("级别"), QStringLiteral("hintLabel"), filterCard));
    m_levelCombo = new QComboBox(filterCard);
    m_levelCombo->setFixedHeight(34);
    m_levelCombo->setMinimumWidth(112);
    m_levelCombo->addItem(QStringLiteral("全部级别"), 0);
    m_levelCombo->addItem(QStringLiteral("警告"), 1);
    m_levelCombo->addItem(QStringLiteral("严重"), 2);
    filterLay->addWidget(m_levelCombo);

    filterLay->addStretch(1);

    auto *refreshBtn = new QPushButton(QStringLiteral("刷新"), filterCard);
    refreshBtn->setFixedHeight(34);
    auto *ackSelBtn = new QPushButton(QStringLiteral("确认选中"), filterCard);
    ackSelBtn->setObjectName(QStringLiteral("primaryBtn"));
    ackSelBtn->setFixedHeight(34);
    auto *ackAllBtn = new QPushButton(QStringLiteral("全部确认"), filterCard);
    ackAllBtn->setFixedHeight(34);
    auto *exportBtn = new QPushButton(QStringLiteral("导出 CSV"), filterCard);
    exportBtn->setFixedHeight(34);
    for (QPushButton *b : {refreshBtn, ackSelBtn, ackAllBtn, exportBtn})
        b->setCursor(Qt::PointingHandCursor);
    filterLay->addWidget(refreshBtn);
    filterLay->addWidget(ackSelBtn);
    filterLay->addWidget(ackAllBtn);
    filterLay->addWidget(exportBtn);
    root->addWidget(filterCard);

    // ---------------- 告警表格 ----------------
    auto *tableCard = makeCard(this);
    auto *tableLay = new QVBoxLayout(tableCard);
    tableLay->setContentsMargins(18, 14, 14, 12);
    tableLay->setSpacing(6);
    auto *head = new QHBoxLayout;
    head->addWidget(makeLabel(QStringLiteral("告警记录"), QStringLiteral("cardTitle"), tableCard));
    head->addWidget(makeLabel(QStringLiteral("超过阈值自动触发 · 环境恢复后自动置为已恢复 · 操作结果写入 SQLite"),
                              QStringLiteral("cardSub"), tableCard));
    head->addStretch(1);
    m_countLabel = makeLabel(QStringLiteral("共 0 条"), QStringLiteral("hintLabel"), tableCard);
    head->addWidget(m_countLabel);
    tableLay->addLayout(head);

    m_model = new AlarmModel(this);
    m_table = new QTableView(tableCard);
    m_table->setModel(m_model);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(42);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(AlarmModel::ColMessage, QHeaderView::Stretch);
    m_table->setColumnWidth(AlarmModel::ColTime, 132);
    m_table->setColumnWidth(AlarmModel::ColRoom, 62);
    m_table->setColumnWidth(AlarmModel::ColMetric, 62);
    m_table->setColumnWidth(AlarmModel::ColKind, 92);
    m_table->setColumnWidth(AlarmModel::ColLevel, 88);
    m_table->setColumnWidth(AlarmModel::ColValue, 98);
    m_table->setColumnWidth(AlarmModel::ColThreshold, 98);
    m_table->setColumnWidth(AlarmModel::ColStatus, 88);
    auto *badge = new BadgeDelegate(m_table);
    m_table->setItemDelegateForColumn(AlarmModel::ColLevel, badge);
    m_table->setItemDelegateForColumn(AlarmModel::ColStatus, badge);
    tableLay->addWidget(m_table, 1);

    auto *foot = new QHBoxLayout;
    foot->addWidget(makeLabel(QStringLiteral("状态流转：未确认 → 已确认（人工确认，仍未恢复）→ 已恢复（环境回到回差范围内自动关闭）"),
                              QStringLiteral("mutedLabel"), tableCard));
    foot->addStretch(1);
    foot->addWidget(makeLabel(QStringLiteral("最多显示最近 500 条"), QStringLiteral("mutedLabel"), tableCard));
    tableLay->addLayout(foot);
    root->addWidget(tableCard, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &AlarmPage::refresh);
    connect(ackSelBtn, &QPushButton::clicked, this, &AlarmPage::ackSelected);
    connect(ackAllBtn, &QPushButton::clicked, this, &AlarmPage::ackAll);
    connect(exportBtn, &QPushButton::clicked, this, &AlarmPage::onExportClicked);
    connect(m_roomCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::refresh);
    connect(m_statusCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::refresh);
    connect(m_levelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::refresh);
}

void AlarmPage::setRooms(const QStringList &rooms)
{
    const QString current = m_roomCombo->currentData().toString();
    const bool old = m_roomCombo->blockSignals(true);
    while (m_roomCombo->count() > 1)
        m_roomCombo->removeItem(1);
    for (const QString &r : rooms)
        m_roomCombo->addItem(r, r);
    const int idx = m_roomCombo->findData(current);
    m_roomCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    m_roomCombo->blockSignals(old);
}

int AlarmPage::statusFilterValue() const
{
    return m_statusCombo->currentData().toInt();
}

int AlarmPage::levelFilterValue() const
{
    return m_levelCombo->currentData().toInt();
}

QString AlarmPage::roomFilterValue() const
{
    return m_roomCombo->currentData().toString();
}

void AlarmPage::refresh()
{
    emit alarmsQueryRequested(statusFilterValue(), roomFilterValue(), levelFilterValue());
}

void AlarmPage::setAlarms(const QVector<AlarmRow> &rows)
{
    m_model->setRows(rows);
    m_countLabel->setText(QStringLiteral("共 %1 条记录").arg(rows.size()));
}

void AlarmPage::setStatusFilter(int statusFilter)
{
    const int idx = m_statusCombo->findData(statusFilter);
    if (idx >= 0)
        m_statusCombo->setCurrentIndex(idx);
}

void AlarmPage::ackSelected()
{
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid()) {
        emit notice(QStringLiteral("请先在列表中选择一条告警记录"), false);
        return;
    }
    const AlarmRow &row = m_model->alarmAt(idx.row());
    if (row.status != QLatin1String("active")) {
        emit notice(QStringLiteral("该告警当前状态为“%1”，无需重复确认").arg(Theme::statusName(row.status)), false);
        return;
    }
    emit ackRequested(row.id);
}

void AlarmPage::ackAll()
{
    emit ackAllRequested();
}

void AlarmPage::ackFirstActive()
{
    for (int i = 0; i < m_model->rowCount(); ++i) {
        const AlarmRow &row = m_model->alarmAt(i);
        if (row.status == QLatin1String("active")) {
            emit ackRequested(row.id);
            return;
        }
    }
    emit notice(QStringLiteral("当前没有未确认的告警"), false);
}

void AlarmPage::onExportClicked()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString name = QStringLiteral("告警记录_%1.csv")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出告警记录"), QDir(dir).filePath(name),
                                                      QStringLiteral("CSV 文件 (*.csv)"));
    if (!path.isEmpty())
        emit exportRequested(path);
}
