#include "ui/strategypage.h"

#include "core/protocol.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableView>
#include <QVBoxLayout>
#include <cmath>

// ===========================================================================
// ThresholdModel
// ===========================================================================
ThresholdModel::ThresholdModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void ThresholdModel::setRows(const QVector<ThresholdRow> &rows)
{
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

int ThresholdModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int ThresholdModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant ThresholdModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColRoom:
        return QStringLiteral("房间");
    case ColAuto:
        return QStringLiteral("自动调节");
    case ColTempHigh:
        return QStringLiteral("温度上限 ℃");
    case ColTempLow:
        return QStringLiteral("温度下限 ℃");
    case ColHumHigh:
        return QStringLiteral("湿度上限 %");
    case ColHumLow:
        return QStringLiteral("湿度下限 %");
    case ColLightLow:
        return QStringLiteral("光照下限 lux");
    case ColCo2High:
        return QStringLiteral("CO₂上限 ppm");
    default:
        return QVariant();
    }
}

QVariant ThresholdModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const ThresholdRow &r = m_rows.at(index.row());
    const int col = index.column();

    if (role == Qt::DisplayRole) {
        switch (col) {
        case ColRoom:
            return r.room;
        case ColAuto:
            return QString();
        case ColTempHigh:
            return QString::number(r.tempHigh, 'f', 1);
        case ColTempLow:
            return QString::number(r.tempLow, 'f', 1);
        case ColHumHigh:
            return QString::number(qRound(r.humHigh));
        case ColHumLow:
            return QString::number(qRound(r.humLow));
        case ColLightLow:
            return QString::number(qRound(r.lightLow));
        case ColCo2High:
            return QString::number(qRound(r.co2High));
        default:
            return QVariant();
        }
    }
    if (role == Qt::EditRole) {
        switch (col) {
        case ColTempHigh:
            return r.tempHigh;
        case ColTempLow:
            return r.tempLow;
        case ColHumHigh:
            return r.humHigh;
        case ColHumLow:
            return r.humLow;
        case ColLightLow:
            return r.lightLow;
        case ColCo2High:
            return r.co2High;
        default:
            return QVariant();
        }
    }
    if (role == Qt::CheckStateRole && col == ColAuto)
        return r.autoEnabled ? Qt::Checked : Qt::Unchecked;
    if (role == Qt::TextAlignmentRole) {
        if (col == ColRoom)
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        return int(Qt::AlignCenter);
    }
    if (role == Qt::FontRole && col == ColRoom) {
        QFont f(QStringLiteral("Microsoft YaHei UI"));
        f.setPixelSize(13);
        f.setWeight(QFont::DemiBold);
        return f;
    }
    if (role == Qt::ToolTipRole) {
        if (col == ColAuto)
            return QStringLiteral("勾选后该房间参与自动调节（还需打开总开关）");
        if (col == ColRoom)
            return QStringLiteral("房间名称来自设备 hello 注册信息");
        return QStringLiteral("双击修改；修改立即生效并写入 SQLite，非法值会被拒绝");
    }
    return QVariant();
}

Qt::ItemFlags ThresholdModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    Qt::ItemFlags f = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
    if (index.column() == ColAuto)
        f |= Qt::ItemIsUserCheckable | Qt::ItemIsEditable;
    else if (index.column() != ColRoom)
        f |= Qt::ItemIsEditable;
    return f;
}

bool ThresholdModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return false;
    const int col = index.column();
    ThresholdRow row = m_rows.at(index.row());

    if (col == ColAuto) {
        if (role != Qt::CheckStateRole && role != Qt::EditRole)
            return false;
        bool on = false;
        if (role == Qt::CheckStateRole)
            on = value.toInt() != 0;
        else
            on = value.toBool();
        if (row.autoEnabled == on)
            return true;
        row.autoEnabled = on;
        m_rows[index.row()] = row;
        emit dataChanged(index, index, {Qt::CheckStateRole, Qt::DisplayRole});
        emit thresholdEdited(row);
        return true;
    }

    if (role != Qt::EditRole || col == ColRoom)
        return false;

    double v = 0.0;
    bool ok = false;
    if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Int) {
        v = value.toDouble();
        ok = std::isfinite(v);
    } else {
        QString text = value.toString().trimmed();
        text.remove(QStringLiteral("℃"));
        text.remove(QStringLiteral("%"));
        text.remove(QStringLiteral("lux"));
        text.remove(QStringLiteral("ppm"));
        v = text.toDouble(&ok);
        ok = ok && std::isfinite(v);
    }
    if (!ok) {
        emit editRejected(QStringLiteral("请输入合法的数字"));
        return false;
    }

    switch (col) {
    case ColTempHigh:
        row.tempHigh = std::round(v * 10.0) / 10.0;
        break;
    case ColTempLow:
        row.tempLow = std::round(v * 10.0) / 10.0;
        break;
    case ColHumHigh:
        row.humHigh = std::round(v);
        break;
    case ColHumLow:
        row.humLow = std::round(v);
        break;
    case ColLightLow:
        row.lightLow = std::round(v);
        break;
    case ColCo2High:
        row.co2High = std::round(v);
        break;
    default:
        return false;
    }

    QString err;
    if (!Protocol::validateThresholds(row, &err)) {
        emit editRejected(err);
        return false;
    }

    m_rows[index.row()] = row;
    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
    emit thresholdEdited(row);
    return true;
}

// ===========================================================================
// ThresholdDelegate
// ===========================================================================
ThresholdDelegate::ThresholdDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QWidget *ThresholdDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                                         const QModelIndex &index) const
{
    Q_UNUSED(option);
    const int col = index.column();
    if (col < ThresholdModel::ColTempHigh || col > ThresholdModel::ColCo2High)
        return nullptr;

    auto *spin = new QDoubleSpinBox(parent);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setAlignment(Qt::AlignCenter);
    spin->setFrame(false);
    spin->setStyleSheet(QStringLiteral("QDoubleSpinBox { background:#FFFFFF; border:2px solid #2563EB; "
                                       "border-radius:6px; padding:1px 4px; font-size:13px; }"));
    switch (col) {
    case ThresholdModel::ColTempHigh:
        spin->setRange(10.0, 50.0);
        spin->setDecimals(1);
        spin->setSingleStep(0.5);
        break;
    case ThresholdModel::ColTempLow:
        spin->setRange(0.0, 35.0);
        spin->setDecimals(1);
        spin->setSingleStep(0.5);
        break;
    case ThresholdModel::ColHumHigh:
        spin->setRange(15.0, 100.0);
        spin->setDecimals(0);
        spin->setSingleStep(1);
        break;
    case ThresholdModel::ColHumLow:
        spin->setRange(5.0, 90.0);
        spin->setDecimals(0);
        spin->setSingleStep(1);
        break;
    case ThresholdModel::ColLightLow:
        spin->setRange(10.0, 5000.0);
        spin->setDecimals(0);
        spin->setSingleStep(10);
        break;
    case ThresholdModel::ColCo2High:
        spin->setRange(400.0, 5000.0);
        spin->setDecimals(0);
        spin->setSingleStep(50);
        break;
    default:
        break;
    }
    return spin;
}

void ThresholdDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    auto *spin = qobject_cast<QDoubleSpinBox *>(editor);
    if (!spin)
        return;
    spin->setValue(index.data(Qt::EditRole).toDouble());
}

void ThresholdDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    auto *spin = qobject_cast<QDoubleSpinBox *>(editor);
    if (!spin)
        return;
    model->setData(index, spin->value(), Qt::EditRole);
}

void ThresholdDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                                              const QModelIndex &index) const
{
    Q_UNUSED(index);
    editor->setGeometry(option.rect.adjusted(4, 4, -4, -4));
}

// ===========================================================================
// StrategyPage
// ===========================================================================
StrategyPage::StrategyPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---------------- 自动调节策略 ----------------
    auto *topCard = makeCard(this);
    auto *topLay = new QVBoxLayout(topCard);
    topLay->setContentsMargins(18, 14, 18, 14);
    topLay->setSpacing(12);

    auto *masterRow = new QHBoxLayout;
    masterRow->setSpacing(10);
    auto *masterCol = new QVBoxLayout;
    masterCol->setSpacing(2);
    masterCol->addWidget(makeLabel(QStringLiteral("自动调节总开关"), QStringLiteral("cardTitle"), topCard));
    masterCol->addWidget(makeLabel(QStringLiteral("关闭后所有房间仅监测与告警，不再自动下发控制命令；手动控制同时解除锁定"),
                                   QStringLiteral("cardSub"), topCard));
    masterRow->addLayout(masterCol, 1);
    m_masterTag = makeLabel(QStringLiteral("已开启"), QStringLiteral("modeTag"), topCard);
    m_masterTag->setProperty("state", QStringLiteral("auto"));
    masterRow->addWidget(m_masterTag);
    m_masterSwitch = new SwitchButton(topCard);
    m_masterSwitch->setCheckedSilent(true);
    masterRow->addWidget(m_masterSwitch);
    topLay->addLayout(masterRow);

    auto *ruleRow = new QHBoxLayout;
    ruleRow->setSpacing(12);
    auto makeRule = [&](const QString &dotName, const QString &title, const QString &text) {
        auto *frame = new QFrame(topCard);
        frame->setObjectName(QStringLiteral("ruleItem"));
        auto *lay = new QHBoxLayout(frame);
        lay->setContentsMargins(14, 12, 14, 12);
        lay->setSpacing(10);
        auto *dot = new QLabel(frame);
        dot->setObjectName(dotName);
        dot->setFixedSize(10, 10);
        lay->addWidget(dot, 0, Qt::AlignTop | Qt::AlignLeft);
        auto *col = new QVBoxLayout;
        col->setSpacing(3);
        col->addWidget(makeLabel(title, QStringLiteral("ruleTitle"), frame));
        auto *body = makeLabel(text, QStringLiteral("ruleText"), frame);
        body->setWordWrap(true);
        col->addWidget(body);
        lay->addLayout(col, 1);
        return frame;
    };
    ruleRow->addWidget(makeRule(QStringLiteral("ruleDotBlue"), QStringLiteral("温度 → 风扇"),
                                QStringLiteral("≥ 上限开启 2 档；≥ 上限 + 2℃ 升 3 档；≤ 上限 − 0.8℃ 关闭风扇，回差 0.8℃。")),
                                1);
    ruleRow->addWidget(makeRule(QStringLiteral("ruleDotAmber"), QStringLiteral("光照 → 补光"),
                                QStringLiteral("光照低于下限时自动开灯 80%；补光只开不自动关，避免自然光叠加造成频繁开关。")),
                                1);
    ruleRow->addWidget(makeRule(QStringLiteral("ruleDotTeal"), QStringLiteral("湿度 → 加湿"),
                                QStringLiteral("湿度 ≤ 下限开启加湿器；≥ 下限 + 5% 关闭加湿器，回差 5%。")),
                                1);
    topLay->addLayout(ruleRow);

    auto *ruleNote = makeLabel(QStringLiteral("告警回差：温度 0.5℃ · 湿度 5% · 光照 30 lux · CO₂ 50 ppm；自动命令冷却 2 秒，"
                                              "每条命令需设备 ack 确认，超时 3 秒记为失败。"),
                               QStringLiteral("hintLabel"), topCard);
    ruleNote->setWordWrap(true);
    topLay->addWidget(ruleNote);
    root->addWidget(topCard);

    // ---------------- 阈值配置表 ----------------
    auto *tableCard = makeCard(this);
    auto *tableLay = new QVBoxLayout(tableCard);
    tableLay->setContentsMargins(18, 14, 18, 12);
    tableLay->setSpacing(8);
    auto *tableHead = new QHBoxLayout;
    tableHead->addWidget(makeLabel(QStringLiteral("房间阈值配置"), QStringLiteral("cardTitle"), tableCard));
    tableHead->addWidget(makeLabel(QStringLiteral("双击单元格修改，保存后立即生效并写入 SQLite；非法阈值会被拒绝"),
                                   QStringLiteral("cardSub"), tableCard));
    tableHead->addStretch(1);
    tableLay->addLayout(tableHead);

    m_model = new ThresholdModel(this);
    m_table = new QTableView(tableCard);
    m_table->setModel(m_model);
    m_table->setItemDelegate(new ThresholdDelegate(m_table));
    m_table->setShowGrid(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_table->setAlternatingRowColors(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(42);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setMinimumSectionSize(70);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ThresholdModel::ColRoom, QHeaderView::Fixed);
    m_table->setColumnWidth(ThresholdModel::ColRoom, 88);
    m_table->horizontalHeader()->setSectionResizeMode(ThresholdModel::ColAuto, QHeaderView::Fixed);
    m_table->setColumnWidth(ThresholdModel::ColAuto, 96);
    m_table->setFocusPolicy(Qt::StrongFocus);
    m_table->setMouseTracking(true);
    tableLay->addWidget(m_table, 1);

    auto *tableFoot = new QHBoxLayout;
    m_footCount = makeLabel(QStringLiteral("共 0 个房间 · 配置表 thresholds"), QStringLiteral("mutedLabel"), tableCard);
    tableFoot->addWidget(m_footCount);
    tableFoot->addStretch(1);
    tableFoot->addWidget(makeLabel(QStringLiteral("校验规则：温度下限 < 上限 − 1℃ · 湿度下限 < 上限 − 5%"),
                                   QStringLiteral("mutedLabel"), tableCard));
    tableLay->addLayout(tableFoot);
    root->addWidget(tableCard, 1);

    connect(m_masterSwitch, &SwitchButton::toggled, this, &StrategyPage::onMasterToggled);
    connect(m_model, &ThresholdModel::thresholdEdited, this, &StrategyPage::onModelEdited);
    connect(m_model, &ThresholdModel::editRejected, this, &StrategyPage::onEditRejected);
}

void StrategyPage::setThresholds(const QVector<ThresholdRow> &rows)
{
    m_model->setRows(rows);
    m_table->resizeColumnsToContents();
    m_table->setColumnWidth(ThresholdModel::ColRoom, 88);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ThresholdModel::ColRoom, QHeaderView::Fixed);
    m_table->setColumnWidth(ThresholdModel::ColRoom, 88);
    m_table->horizontalHeader()->setSectionResizeMode(ThresholdModel::ColAuto, QHeaderView::Fixed);
    m_table->setColumnWidth(ThresholdModel::ColAuto, 96);
    m_footCount->setText(QStringLiteral("共 %1 个房间 · 配置表 thresholds").arg(rows.size()));
}

void StrategyPage::setMasterAuto(bool on)
{
    m_updating = true;
    m_masterSwitch->setCheckedSilent(on);
    m_updating = false;
    m_masterTag->setText(on ? QStringLiteral("已开启") : QStringLiteral("已关闭"));
    m_masterTag->setProperty("state", on ? QStringLiteral("auto") : QStringLiteral("manual"));
    Theme::repolish(m_masterTag);
}

void StrategyPage::onMasterToggled(bool on)
{
    if (m_updating)
        return;
    m_masterTag->setText(on ? QStringLiteral("已开启") : QStringLiteral("已关闭"));
    m_masterTag->setProperty("state", on ? QStringLiteral("auto") : QStringLiteral("manual"));
    Theme::repolish(m_masterTag);
    emit masterAutoRequested(on);
}

void StrategyPage::onModelEdited(const ThresholdRow &row)
{
    emit thresholdEdited(row);
}

void StrategyPage::onEditRejected(const QString &reason)
{
    emit notice(QStringLiteral("阈值未保存：%1").arg(reason), true);
}
