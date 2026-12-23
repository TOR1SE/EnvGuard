#include "ui/historypage.h"

#include "ui/theme.h"
#include "ui/widgets.h"

#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

// ===========================================================================
// TelemetryModel
// ===========================================================================
TelemetryModel::TelemetryModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void TelemetryModel::setRows(const QVector<TelemetryRow> &rows, int total)
{
    Q_UNUSED(total);
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int TelemetryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int TelemetryModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant TelemetryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:
        return QStringLiteral("采集时间");
    case ColRoom:
        return QStringLiteral("房间");
    case ColTemp:
        return QStringLiteral("温度 ℃");
    case ColHum:
        return QStringLiteral("湿度 %");
    case ColLight:
        return QStringLiteral("光照 lux");
    case ColCo2:
        return QStringLiteral("CO₂ ppm");
    default:
        return QVariant();
    }
}

QVariant TelemetryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const TelemetryRow &r = m_rows.at(index.row());
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime:
            return Theme::formatTime(r.ts, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        case ColRoom:
            return r.room;
        case ColTemp:
            return QString::number(r.temperature, 'f', 1);
        case ColHum:
            return QString::number(r.humidity, 'f', 1);
        case ColLight:
            return QString::number(qRound64(r.light));
        case ColCo2:
            return QString::number(qRound64(r.co2));
        default:
            return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColTime || index.column() == ColRoom)
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        return int(Qt::AlignCenter);
    }
    if (role == Qt::ToolTipRole)
        return QStringLiteral("设备 %1 · 报文序号 #%2").arg(r.deviceId).arg(r.id);
    return QVariant();
}

// ===========================================================================
// CommandsModel
// ===========================================================================
CommandsModel::CommandsModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void CommandsModel::setRows(const QVector<CommandRow> &rows, int total)
{
    Q_UNUSED(total);
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int CommandsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int CommandsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant CommandsModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:
        return QStringLiteral("时间");
    case ColRoom:
        return QStringLiteral("房间");
    case ColCmd:
        return QStringLiteral("指令");
    case ColParams:
        return QStringLiteral("参数");
    case ColSource:
        return QStringLiteral("来源");
    case ColStatus:
        return QStringLiteral("结果");
    case ColLatency:
        return QStringLiteral("耗时 ms");
    case ColReason:
        return QStringLiteral("触发说明");
    case ColMessage:
        return QStringLiteral("设备应答");
    default:
        return QVariant();
    }
}

QVariant CommandsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const CommandRow &r = m_rows.at(index.row());
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColTime:
            return Theme::formatTime(r.ts, QStringLiteral("MM-dd HH:mm:ss"));
        case ColRoom:
            return r.room;
        case ColCmd:
            return Theme::commandName(r.cmd);
        case ColParams:
            return Theme::commandParamsText(r.cmd, r.paramsJson);
        case ColSource:
            return Theme::sourceName(r.source);
        case ColStatus:
            return Theme::statusName(r.status);
        case ColLatency:
            return r.latencyMs >= 0 ? QString::number(r.latencyMs) : QStringLiteral("—");
        case ColReason:
            return r.reason;
        case ColMessage:
            return r.message;
        default:
            return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColTime:
        case ColCmd:
        case ColParams:
        case ColSource:
        case ColStatus:
        case ColLatency:
            return int(Qt::AlignCenter);
        default:
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }
    if (role == Qt::ToolTipRole) {
        if (index.column() == ColParams)
            return QStringLiteral("原始参数：%1").arg(r.paramsJson);
        if (index.column() == ColReason)
            return r.reason;
        if (index.column() == ColMessage)
            return r.message;
    }
    return QVariant();
}

// ===========================================================================
// HistoryPage
// ===========================================================================
HistoryPage::HistoryPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---------------- 工具栏 ----------------
    auto *toolCard = makeCard(this);
    auto *toolLay = new QHBoxLayout(toolCard);
    toolLay->setContentsMargins(16, 10, 16, 10);
    toolLay->setSpacing(8);

    m_tabBtns[0] = new QPushButton(QStringLiteral("环境采样"), toolCard);
    m_tabBtns[1] = new QPushButton(QStringLiteral("控制记录"), toolCard);
    for (int i = 0; i < 2; ++i) {
        m_tabBtns[i]->setObjectName(QStringLiteral("segBtn"));
        m_tabBtns[i]->setCheckable(true);
        m_tabBtns[i]->setCursor(Qt::PointingHandCursor);
        m_tabBtns[i]->setMinimumHeight(32);
        toolLay->addWidget(m_tabBtns[i]);
    }
    m_tabBtns[0]->setChecked(true);

    auto *sep = new QFrame(toolCard);
    sep->setFixedSize(1, 24);
    sep->setStyleSheet(QStringLiteral("background:#E5EAF3; border:none;"));
    toolLay->addSpacing(6);
    toolLay->addWidget(sep);
    toolLay->addSpacing(6);

    toolLay->addWidget(makeLabel(QStringLiteral("房间"), QStringLiteral("hintLabel"), toolCard));
    m_roomCombo = new QComboBox(toolCard);
    m_roomCombo->setFixedHeight(34);
    m_roomCombo->setMinimumWidth(100);
    m_roomCombo->addItem(QStringLiteral("全部房间"), QString());
    m_roomCombo->addItem(QStringLiteral("客厅"), QStringLiteral("客厅"));
    m_roomCombo->addItem(QStringLiteral("主卧"), QStringLiteral("主卧"));
    m_roomCombo->addItem(QStringLiteral("书房"), QStringLiteral("书房"));
    m_roomCombo->addItem(QStringLiteral("厨房"), QStringLiteral("厨房"));
    toolLay->addWidget(m_roomCombo);

    toolLay->addWidget(makeLabel(QStringLiteral("时间范围"), QStringLiteral("hintLabel"), toolCard));
    m_rangeCombo = new QComboBox(toolCard);
    m_rangeCombo->setFixedHeight(34);
    m_rangeCombo->setMinimumWidth(128);
    m_rangeCombo->addItem(QStringLiteral("最近 10 分钟"), 0);
    m_rangeCombo->addItem(QStringLiteral("最近 1 小时"), 1);
    m_rangeCombo->addItem(QStringLiteral("今天"), 2);
    m_rangeCombo->addItem(QStringLiteral("全部"), 3);
    m_rangeCombo->setCurrentIndex(1);
    toolLay->addWidget(m_rangeCombo);

    toolLay->addStretch(1);

    auto *refreshBtn = new QPushButton(QStringLiteral("刷新"), toolCard);
    refreshBtn->setFixedHeight(34);
    refreshBtn->setCursor(Qt::PointingHandCursor);
    auto *exportBtn = new QPushButton(QStringLiteral("导出 CSV"), toolCard);
    exportBtn->setObjectName(QStringLiteral("primaryBtn"));
    exportBtn->setFixedHeight(34);
    exportBtn->setCursor(Qt::PointingHandCursor);
    toolLay->addWidget(refreshBtn);
    toolLay->addWidget(exportBtn);
    root->addWidget(toolCard);

    // ---------------- 表格卡片 ----------------
    auto *tableCard = makeCard(this);
    auto *tableLay = new QVBoxLayout(tableCard);
    tableLay->setContentsMargins(12, 12, 12, 12);
    tableLay->setSpacing(6);

    m_stack = new QStackedWidget(tableCard);
    m_teleModel = new TelemetryModel(this);
    m_cmdModel = new CommandsModel(this);

    m_teleTable = new QTableView(m_stack);
    m_teleTable->setModel(m_teleModel);
    m_teleTable->setShowGrid(false);
    m_teleTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_teleTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_teleTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_teleTable->setFocusPolicy(Qt::NoFocus);
    m_teleTable->verticalHeader()->setVisible(false);
    m_teleTable->verticalHeader()->setDefaultSectionSize(38);
    m_teleTable->horizontalHeader()->setHighlightSections(false);
    m_teleTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_teleTable->horizontalHeader()->setSectionResizeMode(TelemetryModel::ColTime, QHeaderView::Fixed);
    m_teleTable->setColumnWidth(TelemetryModel::ColTime, 176);
    m_teleTable->horizontalHeader()->setSectionResizeMode(TelemetryModel::ColRoom, QHeaderView::Fixed);
    m_teleTable->setColumnWidth(TelemetryModel::ColRoom, 84);

    m_cmdTable = new QTableView(m_stack);
    m_cmdTable->setModel(m_cmdModel);
    m_cmdTable->setShowGrid(false);
    m_cmdTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_cmdTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_cmdTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_cmdTable->setFocusPolicy(Qt::NoFocus);
    m_cmdTable->verticalHeader()->setVisible(false);
    m_cmdTable->verticalHeader()->setDefaultSectionSize(42);
    m_cmdTable->horizontalHeader()->setHighlightSections(false);
    m_cmdTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_cmdTable->horizontalHeader()->setSectionResizeMode(CommandsModel::ColReason, QHeaderView::Stretch);
    m_cmdTable->horizontalHeader()->setSectionResizeMode(CommandsModel::ColMessage, QHeaderView::Stretch);
    m_cmdTable->setColumnWidth(CommandsModel::ColTime, 122);
    m_cmdTable->setColumnWidth(CommandsModel::ColRoom, 58);
    m_cmdTable->setColumnWidth(CommandsModel::ColCmd, 74);
    m_cmdTable->setColumnWidth(CommandsModel::ColParams, 116);
    m_cmdTable->setColumnWidth(CommandsModel::ColSource, 88);
    m_cmdTable->setColumnWidth(CommandsModel::ColStatus, 92);
    m_cmdTable->setColumnWidth(CommandsModel::ColLatency, 74);
    auto *badge = new BadgeDelegate(m_cmdTable);
    m_cmdTable->setItemDelegateForColumn(CommandsModel::ColSource, badge);
    m_cmdTable->setItemDelegateForColumn(CommandsModel::ColStatus, badge);

    m_stack->addWidget(m_teleTable);
    m_stack->addWidget(m_cmdTable);
    tableLay->addWidget(m_stack, 1);

    auto *foot = new QHBoxLayout;
    m_teleCount = makeLabel(QStringLiteral("环境采样 0 条"), QStringLiteral("hintLabel"), tableCard);
    m_cmdCount = makeLabel(QStringLiteral("控制记录 0 条"), QStringLiteral("hintLabel"), tableCard);
    foot->addWidget(m_teleCount);
    foot->addWidget(makeLabel(QStringLiteral("·"), QStringLiteral("mutedLabel"), tableCard));
    foot->addWidget(m_cmdCount);
    foot->addStretch(1);
    m_footLabel = makeLabel(QStringLiteral("页面可见时每 4 秒自动刷新 · 最多显示最近 500 条"), QStringLiteral("mutedLabel"), tableCard);
    foot->addWidget(m_footLabel);
    tableLay->addLayout(foot);
    root->addWidget(tableCard, 1);

    m_timer = new QTimer(this);
    m_timer->setInterval(4000);
    connect(m_timer, &QTimer::timeout, this, [this]() { refresh(); });

    connect(m_tabBtns[0], &QPushButton::clicked, this, [this]() { onTabClicked(0); });
    connect(m_tabBtns[1], &QPushButton::clicked, this, [this]() { onTabClicked(1); });
    connect(refreshBtn, &QPushButton::clicked, this, &HistoryPage::refresh);
    connect(exportBtn, &QPushButton::clicked, this, &HistoryPage::onExportClicked);
    connect(m_roomCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &HistoryPage::refresh);
    connect(m_rangeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &HistoryPage::refresh);
}

qint64 HistoryPage::fromMs() const
{
    const QDateTime now = QDateTime::currentDateTime();
    switch (m_rangeCombo->currentData().toInt()) {
    case 0:
        return now.addSecs(-600).toMSecsSinceEpoch();
    case 1:
        return now.addSecs(-3600).toMSecsSinceEpoch();
    case 2:
        return QDateTime(now.date(), QTime(0, 0)).toMSecsSinceEpoch();
    default:
        return 0;
    }
}

QString HistoryPage::roomFilter() const
{
    return m_roomCombo->currentData().toString();
}

void HistoryPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
    m_timer->start();
}

void HistoryPage::hideEvent(QHideEvent *event)
{
    m_timer->stop();
    QWidget::hideEvent(event);
}

void HistoryPage::setTab(int index)
{
    onTabClicked(index);
}

void HistoryPage::onTabClicked(int index)
{
    index = qBound(0, index, 1);
    m_tab = index;
    m_tabBtns[0]->setChecked(index == 0);
    m_tabBtns[1]->setChecked(index == 1);
    m_stack->setCurrentIndex(index);
    refresh();
}

void HistoryPage::refresh()
{
    const qint64 from = fromMs();
    const QString room = roomFilter();
    if (m_tab == 0)
        emit telemetryQueryRequested(room, from, 500);
    else
        emit commandsQueryRequested(room, from, 500);
}

void HistoryPage::setTelemetryRows(const QVector<TelemetryRow> &rows, int total)
{
    m_teleModel->setRows(rows, total);
    m_teleTotal = total;
    m_teleShown = rows.size();
    m_teleCount->setText(QStringLiteral("环境采样 %1 条（显示最近 %2 条）").arg(total).arg(rows.size()));
}

void HistoryPage::setCommandRows(const QVector<CommandRow> &rows, int total)
{
    m_cmdModel->setRows(rows, total);
    m_cmdTotal = total;
    m_cmdShown = rows.size();
    m_cmdCount->setText(QStringLiteral("控制记录 %1 条（显示最近 %2 条）").arg(total).arg(rows.size()));
}

void HistoryPage::onExportClicked()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString base = m_tab == 0 ? QStringLiteral("环境采样") : QStringLiteral("控制记录");
    const QString name = QStringLiteral("%1_%2.csv")
                             .arg(base, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出 %1").arg(base), QDir(dir).filePath(name),
                                                      QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty())
        return;
    if (m_tab == 0)
        emit telemetryExportRequested(roomFilter(), fromMs(), path);
    else
        emit commandsExportRequested(roomFilter(), fromMs(), path);
}
