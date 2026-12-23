#include "ui/commpage.h"

#include "ui/theme.h"
#include "ui/widgets.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTableView>
#include <QVBoxLayout>

namespace {

QString directionText(const QString &dir)
{
    if (dir == QLatin1String("up"))
        return QStringLiteral("↑ 上报");
    if (dir == QLatin1String("down"))
        return QStringLiteral("↓ 下发");
    return QStringLiteral("● 系统");
}

QString typeText(const QString &type)
{
    if (type == QLatin1String("hello"))
        return QStringLiteral("注册");
    if (type == QLatin1String("telemetry"))
        return QStringLiteral("遥测");
    if (type == QLatin1String("heartbeat"))
        return QStringLiteral("心跳");
    if (type == QLatin1String("ack"))
        return QStringLiteral("应答");
    if (type == QLatin1String("command"))
        return QStringLiteral("指令");
    if (type == QLatin1String("error"))
        return QStringLiteral("错误");
    if (type == QLatin1String("timeout"))
        return QStringLiteral("超时");
    if (type == QLatin1String("offline"))
        return QStringLiteral("离线");
    return type;
}

} // namespace

// ===========================================================================
// CommLogModel
// ===========================================================================
CommLogModel::CommLogModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int CommLogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_frames.size();
}

int CommLogModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant CommLogModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColTime:
        return QStringLiteral("时间");
    case ColDir:
        return QStringLiteral("方向");
    case ColDevice:
        return QStringLiteral("设备 / 房间");
    case ColType:
        return QStringLiteral("类型");
    case ColSummary:
        return QStringLiteral("报文摘要");
    default:
        return QVariant();
    }
}

QVariant CommLogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_frames.size())
        return QVariant();
    const LogFrame &f = m_frames.at(index.row());
    const int col = index.column();

    if (role == Qt::DisplayRole) {
        switch (col) {
        case ColTime:
            return Theme::formatTime(f.timeMs, QStringLiteral("HH:mm:ss.zzz"));
        case ColDir:
            return directionText(f.direction);
        case ColDevice:
            if (f.deviceId.isEmpty() || f.deviceId == QLatin1String("-"))
                return QStringLiteral("-");
            return f.room.isEmpty() ? f.deviceId : QStringLiteral("%1 · %2").arg(f.room, f.deviceId);
        case ColType:
            return typeText(f.type);
        case ColSummary:
            return f.summary;
        default:
            return QVariant();
        }
    }
    if (role == DirectionRole)
        return f.direction;
    if (role == TypeRole)
        return f.type;
    if (role == RawRole)
        return f.raw;
    if (role == ErrorRole)
        return f.error;
    if (role == TimeMsRole)
        return f.timeMs;

    if (role == Qt::TextAlignmentRole) {
        if (col == ColTime || col == ColDir || col == ColType)
            return int(Qt::AlignCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (role == Qt::ForegroundRole) {
        if (f.error)
            return Theme::DangerDark;
        if (col == ColDir) {
            if (f.direction == QLatin1String("down"))
                return QColor(0x0D, 0x94, 0x88);
            if (f.direction == QLatin1String("up"))
                return QColor(0x1D, 0x4E, 0xD8);
            return Theme::SubText;
        }
        if (col == ColType)
            return Theme::SubText;
    }
    if (role == Qt::FontRole && f.error && (col == ColType || col == ColSummary)) {
        QFont ft(QStringLiteral("Microsoft YaHei UI"));
        ft.setPixelSize(13);
        ft.setWeight(QFont::DemiBold);
        return ft;
    }
    if (role == Qt::ToolTipRole) {
        const QString raw = f.raw.isEmpty() ? f.summary : f.raw;
        return raw.size() > 300 ? raw.left(300) + QStringLiteral("…") : raw;
    }
    return QVariant();
}

void CommLogModel::appendToModel(const LogFrame &frame)
{
    if (m_frames.size() >= m_maxFrames) {
        const int overflow = m_frames.size() - m_maxFrames + 1;
        beginRemoveRows(QModelIndex(), 0, overflow - 1);
        m_frames.remove(0, overflow);
        endRemoveRows();
    }
    const int row = m_frames.size();
    beginInsertRows(QModelIndex(), row, row);
    m_frames.append(frame);
    endInsertRows();
}

void CommLogModel::appendFrame(const LogFrame &frame)
{
    if (m_paused) {
        m_pending.append(frame);
        if (m_pending.size() > 2000)
            m_pending.remove(0, m_pending.size() - 2000);
        return;
    }
    appendToModel(frame);
}

void CommLogModel::clearFrames()
{
    beginResetModel();
    m_frames.clear();
    m_pending.clear();
    endResetModel();
}

void CommLogModel::setPaused(bool paused)
{
    if (m_paused == paused)
        return;
    m_paused = paused;
    if (!m_paused && !m_pending.isEmpty()) {
        const QVector<LogFrame> pending = m_pending;
        m_pending.clear();
        for (const LogFrame &f : pending)
            appendToModel(f);
    }
}

// ===========================================================================
// CommFilterProxy
// ===========================================================================
CommFilterProxy::CommFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
}

void CommFilterProxy::setDirectionFilter(const QString &dir)
{
    beginFilterChange();
    m_dir = dir;
    endFilterChange();
}

void CommFilterProxy::setTypeFilter(const QString &type)
{
    beginFilterChange();
    m_type = type;
    endFilterChange();
}

bool CommFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (!m_dir.isEmpty()) {
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        if (idx.data(CommLogModel::DirectionRole).toString() != m_dir)
            return false;
    }
    if (!m_type.isEmpty()) {
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        if (idx.data(CommLogModel::TypeRole).toString() != m_type)
            return false;
    }
    return true;
}

// ===========================================================================
// CommPage
// ===========================================================================
CommPage::CommPage(QWidget *parent)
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

    toolLay->addWidget(makeLabel(QStringLiteral("方向"), QStringLiteral("hintLabel"), toolCard));
    m_dirCombo = new QComboBox(toolCard);
    m_dirCombo->setFixedHeight(34);
    m_dirCombo->setMinimumWidth(112);
    m_dirCombo->addItem(QStringLiteral("全部方向"), QString());
    m_dirCombo->addItem(QStringLiteral("↑ 设备上报"), QStringLiteral("up"));
    m_dirCombo->addItem(QStringLiteral("↓ 服务端下发"), QStringLiteral("down"));
    m_dirCombo->addItem(QStringLiteral("● 系统事件"), QStringLiteral("sys"));
    toolLay->addWidget(m_dirCombo);

    toolLay->addWidget(makeLabel(QStringLiteral("类型"), QStringLiteral("hintLabel"), toolCard));
    m_typeCombo = new QComboBox(toolCard);
    m_typeCombo->setFixedHeight(34);
    m_typeCombo->setMinimumWidth(124);
    m_typeCombo->addItem(QStringLiteral("全部类型"), QString());
    m_typeCombo->addItem(QStringLiteral("注册 hello"), QStringLiteral("hello"));
    m_typeCombo->addItem(QStringLiteral("遥测 telemetry"), QStringLiteral("telemetry"));
    m_typeCombo->addItem(QStringLiteral("心跳 heartbeat"), QStringLiteral("heartbeat"));
    m_typeCombo->addItem(QStringLiteral("应答 ack"), QStringLiteral("ack"));
    m_typeCombo->addItem(QStringLiteral("指令 command"), QStringLiteral("command"));
    m_typeCombo->addItem(QStringLiteral("错误 error"), QStringLiteral("error"));
    m_typeCombo->addItem(QStringLiteral("超时 timeout"), QStringLiteral("timeout"));
    m_typeCombo->addItem(QStringLiteral("离线 offline"), QStringLiteral("offline"));
    toolLay->addWidget(m_typeCombo);

    toolLay->addStretch(1);

    m_countLabel = makeLabel(QStringLiteral("共 0 条"), QStringLiteral("hintLabel"), toolCard);
    toolLay->addWidget(m_countLabel);

    auto *sep = new QFrame(toolCard);
    sep->setFixedSize(1, 22);
    sep->setStyleSheet(QStringLiteral("background:#E5EAF3; border:none;"));
    toolLay->addSpacing(4);
    toolLay->addWidget(sep);
    toolLay->addSpacing(4);

    m_pauseLabel = makeLabel(QStringLiteral("暂停滚动"), QStringLiteral("hintLabel"), toolCard);
    toolLay->addWidget(m_pauseLabel);
    m_pauseSwitch = new SwitchButton(toolCard);
    toolLay->addWidget(m_pauseSwitch);

    auto *clearBtn = new QPushButton(QStringLiteral("清空日志"), toolCard);
    clearBtn->setFixedHeight(34);
    clearBtn->setCursor(Qt::PointingHandCursor);
    toolLay->addWidget(clearBtn);
    root->addWidget(toolCard);

    // ---------------- 日志表格 + 原文 ----------------
    auto *mainCard = makeCard(this);
    auto *mainLay = new QVBoxLayout(mainCard);
    mainLay->setContentsMargins(12, 12, 12, 10);
    mainLay->setSpacing(6);

    auto *splitter = new QSplitter(Qt::Vertical, mainCard);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(8);

    m_model = new CommLogModel(this);
    m_proxy = new CommFilterProxy(this);
    m_proxy->setSourceModel(m_model);

    m_table = new QTableView(splitter);
    m_table->setModel(m_proxy);
    m_table->setShowGrid(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(36);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setSectionResizeMode(CommLogModel::ColSummary, QHeaderView::Stretch);
    m_table->setColumnWidth(CommLogModel::ColTime, 104);
    m_table->setColumnWidth(CommLogModel::ColDir, 88);
    m_table->setColumnWidth(CommLogModel::ColDevice, 196);
    m_table->setColumnWidth(CommLogModel::ColType, 92);

    auto *rawBox = new QWidget(splitter);
    rawBox->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *rawLay = new QVBoxLayout(rawBox);
    rawLay->setContentsMargins(4, 4, 4, 2);
    rawLay->setSpacing(4);
    auto *rawHead = new QHBoxLayout;
    m_rawTitle = makeLabel(QStringLiteral("报文原文"), QStringLiteral("cardTitle"), rawBox);
    rawHead->addWidget(m_rawTitle);
    rawHead->addWidget(makeLabel(QStringLiteral("选中上方一条记录，查看格式化 JSON 或事件说明"),
                                 QStringLiteral("cardSub"), rawBox));
    rawHead->addStretch(1);
    rawLay->addLayout(rawHead);
    m_raw = new QPlainTextEdit(rawBox);
    m_raw->setObjectName(QStringLiteral("rawView"));
    m_raw->setReadOnly(true);
    m_raw->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_raw->setPlaceholderText(QStringLiteral("尚未选中报文。点击上方任意一条日志记录，这里会显示设备上报的原始 JSON 或服务端下发的命令报文。"));
    rawLay->addWidget(m_raw, 1);

    splitter->addWidget(m_table);
    splitter->addWidget(rawBox);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({520, 170});
    mainLay->addWidget(splitter, 1);
    root->addWidget(mainCard, 1);

    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &CommPage::onCurrentRowChanged);
    connect(m_dirCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CommPage::onFilterChanged);
    connect(m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CommPage::onFilterChanged);
    connect(m_pauseSwitch, &SwitchButton::toggled, this, &CommPage::onPauseToggled);
    connect(clearBtn, &QPushButton::clicked, this, &CommPage::clearLog);
}

void CommPage::appendFrame(const LogFrame &frame)
{
    QScrollBar *sb = m_table->verticalScrollBar();
    const bool atBottom = sb->value() >= sb->maximum() - 30;
    m_model->appendFrame(frame);
    updateCount();
    if (!m_model->isPaused() && atBottom)
        m_table->scrollToBottom();
}

void CommPage::updateCount()
{
    if (m_model->isPaused()) {
        m_countLabel->setText(QStringLiteral("已暂停 · 显示 %1 条 · 待显示 %2 条")
                                  .arg(m_model->rowCount())
                                  .arg(m_model->pendingCount()));
    } else {
        m_countLabel->setText(QStringLiteral("共 %1 条 · 当前筛选显示 %2 条")
                                  .arg(m_model->frameCount())
                                  .arg(m_proxy->rowCount()));
    }
}

void CommPage::onFilterChanged()
{
    m_proxy->setDirectionFilter(m_dirCombo->currentData().toString());
    m_proxy->setTypeFilter(m_typeCombo->currentData().toString());
    updateCount();
    m_raw->clear();
}

void CommPage::onPauseToggled(bool paused)
{
    m_model->setPaused(paused);
    m_pauseLabel->setText(paused ? QStringLiteral("继续滚动") : QStringLiteral("暂停滚动"));
    updateCount();
    if (!paused) {
        m_table->scrollToBottom();
        m_table->viewport()->update();
    }
}

void CommPage::setPaused(bool paused)
{
    m_pauseSwitch->setChecked(paused);
}

void CommPage::setDirectionFilter(int index)
{
    if (index >= 0 && index < m_dirCombo->count())
        m_dirCombo->setCurrentIndex(index);
}

void CommPage::onCurrentRowChanged(const QModelIndex &current)
{
    showRawForProxyIndex(current);
}

void CommPage::showRawForProxyIndex(const QModelIndex &proxyIndex)
{
    if (!proxyIndex.isValid()) {
        m_raw->clear();
        return;
    }
    const QModelIndex src = m_proxy->mapToSource(proxyIndex);
    if (!src.isValid() || src.row() < 0 || src.row() >= m_model->frameCount())
        return;
    const LogFrame &f = m_model->frameAt(src.row());
    if (f.raw.isEmpty()) {
        m_raw->setPlainText(QStringLiteral("【服务端事件】%1\n时间：%2\n类型：%3\n说明：%4")
                                .arg(typeText(f.type), Theme::formatTime(f.timeMs, QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                                     f.type, f.summary));
        return;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.raw.toUtf8(), &err);
    if (err.error == QJsonParseError::NoError && !doc.isNull())
        m_raw->setPlainText(QString::fromUtf8(doc.toJson(QJsonDocument::Indented)));
    else
        m_raw->setPlainText(f.raw + QStringLiteral("\n\n（该报文不是合法 JSON，按原文显示）"));
}

void CommPage::clearLog()
{
    m_model->clearFrames();
    m_raw->clear();
    updateCount();
}

void CommPage::selectFirstOfType(const QString &type)
{
    for (int row = m_model->frameCount() - 1; row >= 0; --row) {
        if (m_model->frameAt(row).type == type) {
            const QModelIndex srcIdx = m_model->index(row, 0);
            const QModelIndex proxyIdx = m_proxy->mapFromSource(srcIdx);
            if (proxyIdx.isValid()) {
                m_table->selectRow(proxyIdx.row());
                m_table->scrollTo(proxyIdx, QAbstractItemView::PositionAtCenter);
                showRawForProxyIndex(proxyIdx);
            }
            return;
        }
    }
}
