#include "data/engine.h"

#include "core/protocol.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlRecord>
#include <QTextStream>
#include <QDebug>

namespace {

QString alarmKey(const QString &room, const QString &metric, const QString &kind)
{
    return room + QLatin1Char('|') + metric + QLatin1Char('|') + kind;
}

QString sqlTime(const QString &column)
{
    return QStringLiteral("strftime('%Y-%m-%d %H:%M:%S', %1/1000, 'unixepoch', 'localtime')").arg(column);
}

QString csvCell(const QString &raw)
{
    QString v = raw;
    v.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    if (v.contains(QLatin1Char(',')) || v.contains(QLatin1Char('"')) || v.contains(QLatin1Char('\n'))
        || v.contains(QLatin1Char('\r'))) {
        return QLatin1Char('"') + v + QLatin1Char('"');
    }
    return v;
}

const char *kThresholdOrderSql =
    "CASE room WHEN '客厅' THEN 1 WHEN '主卧' THEN 2 WHEN '书房' THEN 3 WHEN '厨房' THEN 4 ELSE 9 END";

} // namespace

Engine::Engine(QObject *parent)
    : QObject(parent)
{
    m_connName = QStringLiteral("envmon_engine_%1").arg(reinterpret_cast<quintptr>(this));
}

Engine::~Engine() = default;

QVector<ThresholdRow> Engine::allThresholds() const
{
    QVector<ThresholdRow> rows;
    rows.reserve(m_thresholds.size());
    QStringList order;
    order << QStringLiteral("客厅") << QStringLiteral("主卧") << QStringLiteral("书房") << QStringLiteral("厨房");
    for (const QString &r : order) {
        if (m_thresholds.contains(r))
            rows.append(m_thresholds.value(r));
    }
    for (auto it = m_thresholds.constBegin(); it != m_thresholds.constEnd(); ++it) {
        if (!order.contains(it.key()))
            rows.append(it.value());
    }
    return rows;
}

void Engine::initialize(const QString &dbPath)
{
    if (m_ready)
        return;
    const QFileInfo fi(dbPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        emit initialized(false, QStringLiteral("无法创建数据目录：%1").arg(fi.absolutePath()));
        return;
    }
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connName);
    m_db.setDatabaseName(dbPath);
    if (!m_db.open()) {
        emit initialized(false, QStringLiteral("打开数据库失败：%1").arg(m_db.lastError().text()));
        return;
    }
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    q.exec(QStringLiteral("PRAGMA busy_timeout=3000"));

    const QStringList schema = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS devices ("
                       "device_id TEXT PRIMARY KEY, room TEXT NOT NULL, model TEXT, firmware TEXT, "
                       "first_seen INTEGER, last_seen INTEGER)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS telemetry ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT NOT NULL, room TEXT NOT NULL, "
                       "ts INTEGER NOT NULL, temperature REAL, humidity REAL, light REAL, co2 REAL, seq INTEGER)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_telemetry_room_ts ON telemetry(room, ts)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_telemetry_ts ON telemetry(ts)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS thresholds ("
                       "room TEXT PRIMARY KEY, temp_high REAL, temp_low REAL, hum_high REAL, hum_low REAL, "
                       "light_low REAL, co2_high REAL, auto_enabled INTEGER DEFAULT 1)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS alarms ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, ts INTEGER, room TEXT, device_id TEXT, metric TEXT, "
                       "kind TEXT, level TEXT, value REAL, threshold REAL, message TEXT, "
                       "status TEXT DEFAULT 'active', acked_at INTEGER DEFAULT 0, resolved_at INTEGER DEFAULT 0)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_alarms_status ON alarms(status)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_alarms_ts ON alarms(ts)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS commands ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, ts INTEGER, acked_ts INTEGER DEFAULT 0, room TEXT, "
                       "device_id TEXT, cmd TEXT, params TEXT, source TEXT, reason TEXT, status TEXT, message TEXT, "
                       "latency_ms INTEGER DEFAULT -1)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_commands_ts ON commands(ts)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT)"),
    };
    for (const QString &sql : schema) {
        if (!q.exec(sql)) {
            emit initialized(false, QStringLiteral("初始化数据表失败：%1").arg(q.lastError().text()));
            return;
        }
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // 上次运行遗留的未恢复告警与挂起指令：启动时归档，避免陈旧状态干扰
    q.prepare(QStringLiteral("UPDATE alarms SET status='resolved', resolved_at=?, "
                             "message = message || '（上次运行遗留，启动时归档）' "
                             "WHERE status IN ('active','acked')"));
    q.addBindValue(now);
    q.exec();
    q.exec(QStringLiteral("UPDATE commands SET status='timeout', message='服务重启，指令未收到应答' "
                          "WHERE status='pending'"));

    // 加载设置
    m_autoMaster = true;
    if (q.exec(QStringLiteral("SELECT value FROM settings WHERE key='auto_master'"))) {
        if (q.next())
            m_autoMaster = q.value(0).toString() != QLatin1String("0");
    }

    // 加载阈值配置
    m_thresholds.clear();
    q.prepare(QStringLiteral("SELECT room, temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled "
                             "FROM thresholds ORDER BY %1, room")
                  .arg(QLatin1String(kThresholdOrderSql)));
    if (q.exec()) {
        while (q.next())
            m_thresholds.insert(q.value(0).toString(), readThreshold(q));
    }

    // 预置四个默认房间的阈值，保证模拟器尚未接入时策略页也能查看与配置
    const QStringList defaultRooms{QStringLiteral("客厅"), QStringLiteral("主卧"), QStringLiteral("书房"), QStringLiteral("厨房")};
    for (const QString &room : defaultRooms) {
        if (m_thresholds.contains(room))
            continue;
        ThresholdRow th;
        th.room = room;
        QSqlQuery ins(m_db);
        ins.prepare(QStringLiteral("INSERT OR IGNORE INTO thresholds"
                                   "(room, temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled) "
                                   "VALUES(?,?,?,?,?,?,?,?)"));
        ins.addBindValue(th.room);
        ins.addBindValue(th.tempHigh);
        ins.addBindValue(th.tempLow);
        ins.addBindValue(th.humHigh);
        ins.addBindValue(th.humLow);
        ins.addBindValue(th.lightLow);
        ins.addBindValue(th.co2High);
        ins.addBindValue(th.autoEnabled ? 1 : 0);
        ins.exec();
        m_thresholds.insert(room, th);
    }

    m_ready = true;
    refreshActiveAlarmCount();
    emit thresholdsLoaded(allThresholds());
    emit autoMasterChanged(m_autoMaster);
    emit initialized(true, dbPath);
}

void Engine::shutdown()
{
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connName);
    m_ready = false;
}

ThresholdRow Engine::readThreshold(const QSqlQuery &q)
{
    ThresholdRow r;
    r.room = q.value(0).toString();
    r.tempHigh = q.value(1).toDouble();
    r.tempLow = q.value(2).toDouble();
    r.humHigh = q.value(3).toDouble();
    r.humLow = q.value(4).toDouble();
    r.lightLow = q.value(5).toDouble();
    r.co2High = q.value(6).toDouble();
    r.autoEnabled = q.value(7).toInt() != 0;
    return r;
}

AlarmRow Engine::readAlarm(const QSqlQuery &q)
{
    AlarmRow a;
    a.id = q.value(0).toLongLong();
    a.ts = q.value(1).toLongLong();
    a.ackedAt = q.value(2).toLongLong();
    a.resolvedAt = q.value(3).toLongLong();
    a.room = q.value(4).toString();
    a.deviceId = q.value(5).toString();
    a.metric = q.value(6).toString();
    a.kind = q.value(7).toString();
    a.level = q.value(8).toString();
    a.message = q.value(9).toString();
    a.status = q.value(10).toString();
    a.value = q.value(11).toDouble();
    a.threshold = q.value(12).toDouble();
    return a;
}

bool Engine::ensureThreshold(const QString &room, ThresholdRow *out)
{
    auto it = m_thresholds.find(room);
    if (it != m_thresholds.end()) {
        if (out)
            *out = it.value();
        return true;
    }
    ThresholdRow th;
    th.room = room;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT room, temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled "
                             "FROM thresholds WHERE room = ?"));
    q.addBindValue(room);
    if (q.exec() && q.next()) {
        th = readThreshold(q);
    } else {
        q.prepare(QStringLiteral("INSERT OR REPLACE INTO thresholds"
                                 "(room, temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled) "
                                 "VALUES(?,?,?,?,?,?,?,?)"));
        q.addBindValue(th.room);
        q.addBindValue(th.tempHigh);
        q.addBindValue(th.tempLow);
        q.addBindValue(th.humHigh);
        q.addBindValue(th.humLow);
        q.addBindValue(th.lightLow);
        q.addBindValue(th.co2High);
        q.addBindValue(th.autoEnabled ? 1 : 0);
        if (!q.exec()) {
            emit errorOccurred(QStringLiteral("initThreshold"), q.lastError().text());
            return false;
        }
    }
    m_thresholds.insert(room, th);
    if (out)
        *out = th;
    emit thresholdsLoaded(allThresholds());
    return true;
}

int Engine::refreshActiveAlarmCount()
{
    int count = m_activeAlarmCount;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM alarms WHERE status IN ('active','acked')")) && q.next())
        count = q.value(0).toInt();
    if (count != m_activeAlarmCount) {
        m_activeAlarmCount = count;
        emit activeAlarmCountChanged(count);
    }
    return count;
}

void Engine::ingestTelemetry(const TelemetrySample &sample)
{
    if (!m_ready)
        return;
    const qint64 now = sample.receivedMs > 0 ? sample.receivedMs : QDateTime::currentMSecsSinceEpoch();

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO devices(device_id, room, first_seen, last_seen) VALUES(?,?,?,?) "
                             "ON CONFLICT(device_id) DO UPDATE SET room=excluded.room, last_seen=excluded.last_seen"));
    q.addBindValue(sample.deviceId);
    q.addBindValue(sample.room);
    q.addBindValue(now);
    q.addBindValue(now);
    if (!q.exec())
        emit errorOccurred(QStringLiteral("upsertDevice"), q.lastError().text());

    q.prepare(QStringLiteral("INSERT INTO telemetry(device_id, room, ts, temperature, humidity, light, co2, seq) "
                             "VALUES(?,?,?,?,?,?,?,?)"));
    q.addBindValue(sample.deviceId);
    q.addBindValue(sample.room);
    q.addBindValue(now);
    q.addBindValue(sample.temperature);
    q.addBindValue(sample.humidity);
    q.addBindValue(sample.light);
    q.addBindValue(sample.co2);
    q.addBindValue(sample.seq);
    if (!q.exec())
        emit errorOccurred(QStringLiteral("insertTelemetry"), q.lastError().text());

    ThresholdRow th;
    if (!ensureThreshold(sample.room, &th))
        return;

    // ---- 告警评估 ----
    const QVector<AlarmSignal> sigs = m_rules.evaluateAlarms(sample, th);
    bool alarmMutated = false;
    for (const AlarmSignal &sig : sigs) {
        if (sig.active) {
            auto it = m_alarmIds.find(sig.key);
            if (it == m_alarmIds.end()) {
                QSqlQuery ins(m_db);
                ins.prepare(QStringLiteral("INSERT INTO alarms"
                                           "(ts, room, device_id, metric, kind, level, value, threshold, message, status) "
                                           "VALUES(?,?,?,?,?,?,?,?,?,'active')"));
                ins.addBindValue(now);
                ins.addBindValue(sample.room);
                ins.addBindValue(sample.deviceId);
                ins.addBindValue(sig.metric);
                ins.addBindValue(sig.kind);
                ins.addBindValue(sig.level);
                ins.addBindValue(sig.value);
                ins.addBindValue(sig.threshold);
                ins.addBindValue(sig.message);
                if (!ins.exec()) {
                    emit errorOccurred(QStringLiteral("insertAlarm"), ins.lastError().text());
                    continue;
                }
                const qint64 id = ins.lastInsertId().toLongLong();
                m_alarmIds.insert(sig.key, id);

                AlarmRow row;
                row.id = id;
                row.ts = now;
                row.room = sample.room;
                row.deviceId = sample.deviceId;
                row.metric = sig.metric;
                row.kind = sig.kind;
                row.level = sig.level;
                row.value = sig.value;
                row.threshold = sig.threshold;
                row.message = sig.message;
                row.status = QStringLiteral("active");
                emit alarmRaised(row, true);
                alarmMutated = true;
            } else {
                QSqlQuery upd(m_db);
                upd.prepare(QStringLiteral("UPDATE alarms SET level=?, value=?, threshold=?, message=? "
                                           "WHERE id=? AND status IN ('active','acked')"));
                upd.addBindValue(sig.level);
                upd.addBindValue(sig.value);
                upd.addBindValue(sig.threshold);
                upd.addBindValue(sig.message);
                upd.addBindValue(it.value());
                upd.exec();

                AlarmRow row;
                row.id = it.value();
                row.room = sample.room;
                row.deviceId = sample.deviceId;
                row.metric = sig.metric;
                row.kind = sig.kind;
                row.level = sig.level;
                row.value = sig.value;
                row.threshold = sig.threshold;
                row.message = sig.message;
                row.status = QStringLiteral("active");
                emit alarmRaised(row, false);
            }
        } else {
            auto it = m_alarmIds.find(sig.key);
            if (it != m_alarmIds.end()) {
                const qint64 id = it.value();
                QSqlQuery upd(m_db);
                upd.prepare(QStringLiteral("UPDATE alarms SET status='resolved', resolved_at=?, value=?, "
                                           "message='环境指标已恢复正常' WHERE id=?"));
                upd.addBindValue(now);
                upd.addBindValue(sig.value);
                upd.addBindValue(id);
                upd.exec();
                m_alarmIds.erase(it);

                AlarmRow row;
                row.id = id;
                row.room = sample.room;
                row.metric = sig.metric;
                row.kind = sig.kind;
                row.value = sig.value;
                row.threshold = sig.threshold;
                row.message = QStringLiteral("环境指标已恢复正常");
                row.status = QStringLiteral("resolved");
                row.resolvedAt = now;
                emit alarmRaised(row, false);
                alarmMutated = true;
            }
        }
    }
    if (alarmMutated || !sigs.isEmpty())
        emit alarmsChanged();
    refreshActiveAlarmCount();

    // ---- 自动调节策略：满足条件时提出命令，由通信层下发 ----
    const QVector<CommandProposal> proposals = m_rules.evaluateAuto(sample, th, m_autoMaster, now);
    for (const CommandProposal &p : proposals) {
        emit commandRequested(p.deviceId, p.cmd, p.params, QStringLiteral("auto"), p.reason);
    }

    emit telemetryStored(sample);
}

void Engine::recordCommandResult(const CommandResult &result)
{
    if (!m_ready)
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO commands"
                             "(ts, acked_ts, room, device_id, cmd, params, source, reason, status, message, latency_ms) "
                             "VALUES(?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(result.ts);
    q.addBindValue(result.ackedTs);
    q.addBindValue(result.room);
    q.addBindValue(result.deviceId);
    q.addBindValue(result.cmd);
    q.addBindValue(Protocol::compactJson(result.params));
    q.addBindValue(result.source);
    q.addBindValue(result.reason);
    q.addBindValue(result.status);
    q.addBindValue(result.message);
    q.addBindValue(result.latencyMs);
    if (!q.exec())
        emit errorOccurred(QStringLiteral("insertCommand"), q.lastError().text());
}

void Engine::setAutoMaster(bool on)
{
    if (!m_ready)
        return;
    if (m_autoMaster == on)
        return;
    m_autoMaster = on;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO settings(key, value) VALUES('auto_master', ?)"));
    q.addBindValue(on ? QStringLiteral("1") : QStringLiteral("0"));
    q.exec();
    m_rules.resetAutoCooldown();
    emit autoMasterChanged(on);
}

void Engine::updateThreshold(const ThresholdRow &row)
{
    if (!m_ready)
        return;
    QString err;
    if (!Protocol::validateThresholds(row, &err)) {
        emit thresholdSaved(false, err);
        return;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE thresholds SET temp_high=?, temp_low=?, hum_high=?, hum_low=?, "
                             "light_low=?, co2_high=?, auto_enabled=? WHERE room=?"));
    q.addBindValue(row.tempHigh);
    q.addBindValue(row.tempLow);
    q.addBindValue(row.humHigh);
    q.addBindValue(row.humLow);
    q.addBindValue(row.lightLow);
    q.addBindValue(row.co2High);
    q.addBindValue(row.autoEnabled ? 1 : 0);
    q.addBindValue(row.room);
    if (!q.exec()) {
        emit thresholdSaved(false, QStringLiteral("写入失败：%1").arg(q.lastError().text()));
        return;
    }
    if (q.numRowsAffected() == 0) {
        q.prepare(QStringLiteral("INSERT INTO thresholds"
                                 "(room, temp_high, temp_low, hum_high, hum_low, light_low, co2_high, auto_enabled) "
                                 "VALUES(?,?,?,?,?,?,?,?)"));
        q.addBindValue(row.room);
        q.addBindValue(row.tempHigh);
        q.addBindValue(row.tempLow);
        q.addBindValue(row.humHigh);
        q.addBindValue(row.humLow);
        q.addBindValue(row.lightLow);
        q.addBindValue(row.co2High);
        q.addBindValue(row.autoEnabled ? 1 : 0);
        if (!q.exec()) {
            emit thresholdSaved(false, QStringLiteral("写入失败：%1").arg(q.lastError().text()));
            return;
        }
    }
    m_thresholds.insert(row.room, row);
    m_rules.resetAutoCooldown();
    emit thresholdsLoaded(allThresholds());
    emit thresholdSaved(true, QStringLiteral("%1 阈值配置已保存").arg(row.room));
}

void Engine::ackAlarm(qint64 id)
{
    if (!m_ready)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE alarms SET status='acked', acked_at=? WHERE id=? AND status='active'"));
    q.addBindValue(now);
    q.addBindValue(id);
    q.exec();
    emit alarmsChanged();
    refreshActiveAlarmCount();
}

void Engine::ackAllAlarms()
{
    if (!m_ready)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE alarms SET status='acked', acked_at=? WHERE status='active'"));
    q.addBindValue(now);
    q.exec();
    emit alarmsChanged();
    refreshActiveAlarmCount();
}

void Engine::queryThresholds()
{
    if (!m_ready)
        return;
    emit thresholdsLoaded(allThresholds());
}

QStringList Engine::whereClause(const QString &room, qint64 fromMs, QStringList *binds) const
{
    QStringList conds;
    if (!room.isEmpty()) {
        conds << QStringLiteral("room = ?");
        binds->append(room);
    }
    if (fromMs > 0) {
        conds << QStringLiteral("ts >= ?");
        binds->append(QString::number(fromMs));
    }
    return conds;
}

void Engine::queryAlarms(int statusFilter, const QString &room, int levelFilter)
{
    if (!m_ready)
        return;
    QStringList conds;
    QStringList binds;
    switch (statusFilter) {
    case 1:
        conds << QStringLiteral("status IN ('active','acked')");
        break;
    case 2:
        conds << QStringLiteral("status = 'active'");
        break;
    case 3:
        conds << QStringLiteral("status = 'acked'");
        break;
    case 4:
        conds << QStringLiteral("status = 'resolved'");
        break;
    default:
        break;
    }
    if (!room.isEmpty()) {
        conds << QStringLiteral("room = ?");
        binds << room;
    }
    if (levelFilter == 1)
        conds << QStringLiteral("level = 'warning'");
    else if (levelFilter == 2)
        conds << QStringLiteral("level = 'critical'");

    QString sql = QStringLiteral("SELECT id, ts, acked_at, resolved_at, room, device_id, metric, kind, level, message, "
                                 "status, value, threshold FROM alarms");
    if (!conds.isEmpty())
        sql += QStringLiteral(" WHERE ") + conds.join(QStringLiteral(" AND "));
    sql += QStringLiteral(" ORDER BY CASE WHEN status IN ('active','acked') THEN 0 ELSE 1 END, ts DESC LIMIT 500");

    QSqlQuery q(m_db);
    q.prepare(sql);
    for (const QString &b : binds)
        q.addBindValue(b);

    QVector<AlarmRow> rows;
    if (q.exec()) {
        while (q.next())
            rows.append(readAlarm(q));
    } else {
        emit errorOccurred(QStringLiteral("queryAlarms"), q.lastError().text());
    }
    emit alarmsLoaded(rows);
}

void Engine::queryTelemetry(const QString &room, qint64 fromMs, int limit)
{
    if (!m_ready)
        return;
    QStringList binds;
    const QStringList conds = whereClause(room, fromMs, &binds);
    const QString where = conds.isEmpty() ? QString() : QStringLiteral(" WHERE ") + conds.join(QStringLiteral(" AND "));

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM telemetry") + where);
    for (const QString &b : binds)
        q.addBindValue(b);
    int total = 0;
    if (q.exec() && q.next())
        total = q.value(0).toInt();

    q.prepare(QStringLiteral("SELECT id, ts, room, device_id, temperature, humidity, light, co2 FROM telemetry") + where
              + QStringLiteral(" ORDER BY ts DESC, id DESC LIMIT ?"));
    for (const QString &b : binds)
        q.addBindValue(b);
    q.addBindValue(qBound(1, limit, 5000));
    QVector<TelemetryRow> rows;
    if (q.exec()) {
        while (q.next()) {
            TelemetryRow r;
            r.id = q.value(0).toLongLong();
            r.ts = q.value(1).toLongLong();
            r.room = q.value(2).toString();
            r.deviceId = q.value(3).toString();
            r.temperature = q.value(4).toDouble();
            r.humidity = q.value(5).toDouble();
            r.light = q.value(6).toDouble();
            r.co2 = q.value(7).toDouble();
            rows.append(r);
        }
    } else {
        emit errorOccurred(QStringLiteral("queryTelemetry"), q.lastError().text());
    }
    emit telemetryLoaded(rows, total);
}

void Engine::queryCommands(const QString &room, qint64 fromMs, int limit)
{
    if (!m_ready)
        return;
    QStringList binds;
    const QStringList conds = whereClause(room, fromMs, &binds);
    const QString where = conds.isEmpty() ? QString() : QStringLiteral(" WHERE ") + conds.join(QStringLiteral(" AND "));

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM commands") + where);
    for (const QString &b : binds)
        q.addBindValue(b);
    int total = 0;
    if (q.exec() && q.next())
        total = q.value(0).toInt();

    q.prepare(QStringLiteral("SELECT id, ts, acked_ts, room, device_id, cmd, params, source, reason, status, message, "
                             "latency_ms FROM commands") + where + QStringLiteral(" ORDER BY ts DESC, id DESC LIMIT ?"));
    for (const QString &b : binds)
        q.addBindValue(b);
    q.addBindValue(qBound(1, limit, 5000));
    QVector<CommandRow> rows;
    if (q.exec()) {
        while (q.next()) {
            CommandRow r;
            r.id = q.value(0).toLongLong();
            r.ts = q.value(1).toLongLong();
            r.ackedTs = q.value(2).toLongLong();
            r.room = q.value(3).toString();
            r.deviceId = q.value(4).toString();
            r.cmd = q.value(5).toString();
            r.paramsJson = q.value(6).toString();
            r.source = q.value(7).toString();
            r.reason = q.value(8).toString();
            r.status = q.value(9).toString();
            r.message = q.value(10).toString();
            r.latencyMs = q.value(11).toInt();
            rows.append(r);
        }
    } else {
        emit errorOccurred(QStringLiteral("queryCommands"), q.lastError().text());
    }
    emit commandsLoaded(rows, total);
}

bool Engine::writeCsv(const QString &kind, const QString &path, const QString &header, const QString &sql,
                      const QStringList &binds)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit exportFinished(kind, false, path, 0, QStringLiteral("无法写入文件：%1").arg(file.errorString()));
        return false;
    }
    QTextStream ts(&file);
    ts.setEncoding(QStringConverter::Utf8);
    ts << QChar(0xFEFF) << header << "\r\n";
    QSqlQuery q(m_db);
    q.prepare(sql);
    for (const QString &b : binds)
        q.addBindValue(b);
    int rows = 0;
    if (!q.exec()) {
        file.close();
        emit exportFinished(kind, false, path, 0, QStringLiteral("查询失败：%1").arg(q.lastError().text()));
        return false;
    }
    while (q.next()) {
        const int n = q.record().count();
        QStringList cells;
        cells.reserve(n);
        for (int i = 0; i < n; ++i)
            cells << csvCell(q.value(i).toString());
        ts << cells.join(QLatin1Char(',')) << "\r\n";
        ++rows;
    }
    file.close();
    Q_UNUSED(now);
    emit exportFinished(kind, true, path, rows, QStringLiteral("已导出 %1 条记录").arg(rows));
    return true;
}

void Engine::exportTelemetryCsv(const QString &room, qint64 fromMs, const QString &path)
{
    if (!m_ready)
        return;
    QStringList binds;
    const QStringList conds = whereClause(room, fromMs, &binds);
    const QString where = conds.isEmpty() ? QString() : QStringLiteral(" WHERE ") + conds.join(QStringLiteral(" AND "));
    const QString sql = QStringLiteral("SELECT %1, room, device_id, printf('%.1f', temperature), "
                                       "printf('%.1f', humidity), printf('%.0f', light), printf('%.0f', co2) "
                                       "FROM telemetry%2 ORDER BY ts DESC")
                            .arg(sqlTime(QStringLiteral("ts")), where);
    writeCsv(QStringLiteral("telemetry"), path, QStringLiteral("时间,房间,设备ID,温度(℃),湿度(%),光照(lux),CO₂(ppm)"),
             sql, binds);
}

void Engine::exportCommandsCsv(const QString &room, qint64 fromMs, const QString &path)
{
    if (!m_ready)
        return;
    QStringList binds;
    const QStringList conds = whereClause(room, fromMs, &binds);
    const QString where = conds.isEmpty() ? QString() : QStringLiteral(" WHERE ") + conds.join(QStringLiteral(" AND "));
    const QString sql =
        QStringLiteral("SELECT %1, room, device_id, cmd, params, "
                       "CASE source WHEN 'auto' THEN '自动策略' ELSE '手动' END, "
                       "CASE status WHEN 'ok' THEN '已执行' WHEN 'failed' THEN '执行失败' "
                       "WHEN 'timeout' THEN '应答超时' ELSE status END, "
                       "CASE WHEN latency_ms >= 0 THEN printf('%d', latency_ms) ELSE '-' END, message, "
                       "CASE WHEN acked_ts > 0 THEN %2 ELSE '' END "
                       "FROM commands%3 ORDER BY ts DESC")
            .arg(sqlTime(QStringLiteral("ts")), sqlTime(QStringLiteral("acked_ts")), where);
    writeCsv(QStringLiteral("commands"), path,
             QStringLiteral("时间,房间,设备ID,指令,参数,来源,结果,耗时(ms),说明,应答时间"), sql, binds);
}

void Engine::exportAlarmsCsv(const QString &path)
{
    if (!m_ready)
        return;
    const QString sql =
        QStringLiteral("SELECT %1, room, "
                       "CASE metric WHEN 'temperature' THEN '温度' WHEN 'humidity' THEN '湿度' "
                       "WHEN 'light' THEN '光照' WHEN 'co2' THEN 'CO₂' ELSE metric END, "
                       "CASE kind WHEN 'high' THEN '超上限' ELSE '低于下限' END, "
                       "CASE level WHEN 'critical' THEN '严重' ELSE '警告' END, "
                       "printf('%.1f', value), printf('%.1f', threshold), "
                       "CASE status WHEN 'active' THEN '未确认' WHEN 'acked' THEN '已确认' "
                       "WHEN 'resolved' THEN '已恢复' ELSE status END, message, "
                       "CASE WHEN acked_at > 0 THEN %2 ELSE '' END, "
                       "CASE WHEN resolved_at > 0 THEN %3 ELSE '' END "
                       "FROM alarms ORDER BY ts DESC")
            .arg(sqlTime(QStringLiteral("ts")), sqlTime(QStringLiteral("acked_at")),
                 sqlTime(QStringLiteral("resolved_at")));
    writeCsv(QStringLiteral("alarms"), path,
             QStringLiteral("时间,房间,指标,类型,级别,数值,阈值,状态,说明,确认时间,恢复时间"), sql, QStringList());
}
