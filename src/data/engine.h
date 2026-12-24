#pragma once

#include "core/ruleengine.h"
#include "core/types.h"

#include <QHash>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QVector>

// ---------------------------------------------------------------------------
// 数据引擎：运行在独立工作线程�?
//   - SQLite 持久化（设备、遥测、阈值、告警、控制指令）
//   - 告警评估与自动调节策略（RuleEngine�?
//   - 历史查询、CSV 导出
// 所有写库操作都在本线程内完成，界面线程通过排队信号调用，避免阻�? UI
// ---------------------------------------------------------------------------
class Engine : public QObject
{
    Q_OBJECT

public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

public slots:
    void initialize(const QString &dbPath);
    void shutdown();

    // 设备遥测入库 -> 告警评估 -> 自动策略
    void ingestTelemetry(const TelemetrySample &sample);
    // 控制指令执行结果入库（手�?/自动，成�?/失败/超时�?
    void recordCommandResult(const CommandResult &result);

    void setAutoMaster(bool on);
    void updateThreshold(const ThresholdRow &row);

    void ackAlarm(qint64 id);
    void ackAllAlarms();

    void queryThresholds();
    void queryAlarms(int statusFilter, const QString &room, int levelFilter);
    void queryTelemetry(const QString &room, qint64 fromMs, int limit);
    void queryCommands(const QString &room, qint64 fromMs, int limit);

    void exportTelemetryCsv(const QString &room, qint64 fromMs, const QString &path);
    void exportCommandsCsv(const QString &room, qint64 fromMs, const QString &path);
    void exportAlarmsCsv(const QString &path);

signals:
    void initialized(bool ok, const QString &message);
    void telemetryStored(const TelemetrySample &sample);
    void alarmsChanged();
    void alarmRaised(const AlarmRow &row, bool isNew);
    void activeAlarmCountChanged(int count);

    void thresholdsLoaded(const QVector<ThresholdRow> &rows);
    void thresholdSaved(bool ok, const QString &message);
    void autoMasterChanged(bool on);

    void commandRequested(const QString &deviceId, const QString &cmd, const QJsonObject &params,
                          const QString &source, const QString &reason);

    void alarmsLoaded(const QVector<AlarmRow> &rows);
    void telemetryLoaded(const QVector<TelemetryRow> &rows, int total);
    void commandsLoaded(const QVector<CommandRow> &rows, int total);
    void exportFinished(const QString &kind, bool ok, const QString &path, int rows, const QString &message);
    void errorOccurred(const QString &context, const QString &message);

private:
    bool ensureThreshold(const QString &room, ThresholdRow *out = nullptr);
    int refreshActiveAlarmCount();
    QStringList whereClause(const QString &room, qint64 fromMs, QStringList *binds) const;
    static AlarmRow readAlarm(const QSqlQuery &q);
    static ThresholdRow readThreshold(const QSqlQuery &q);
    QVector<ThresholdRow> allThresholds() const;
    bool writeCsv(const QString &kind, const QString &path, const QString &header, const QString &sql,
                  const QStringList &binds);

    QSqlDatabase m_db;
    QString m_connName;
    bool m_ready = false;
    bool m_autoMaster = true;
    RuleEngine m_rules;
    QHash<QString, ThresholdRow> m_thresholds;
    QHash<QString, qint64> m_alarmIds; // alarm key -> 数据库行 id
    int m_activeAlarmCount = 0;
};
