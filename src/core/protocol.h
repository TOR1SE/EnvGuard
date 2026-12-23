#pragma once

#include "core/types.h"
#include <QJsonObject>
#include <QString>

// ---------------------------------------------------------------------------
// 通信协议：TCP 上的 NDJSON（一行一条 JSON 报文，UTF-8 编码）
// 设备 -> Qt : hello / telemetry / heartbeat / ack
// Qt -> 设备 : command / error
// ---------------------------------------------------------------------------
namespace Protocol {

inline constexpr int kDefaultPort = 9527;
inline constexpr int kCommandTimeoutMs = 3000;   // 命令等待 ack 的超时时间
inline constexpr int kOfflineTimeoutMs = 6500;   // 超过该时间无任何报文判定离线
inline constexpr int kMaxLineBytes = 64 * 1024;  // 单行报文上限，防止异常连接耗尽内存
inline constexpr int kHeartbeatMs = 3000;        // 模拟器心跳周期

QJsonObject actuatorsToJson(const ActuatorState &a);
ActuatorState actuatorsFromJson(const QJsonObject &o);

QString buildHello(const QString &deviceId, const QString &room, const QString &model, const QString &fw);
QString buildTelemetry(const QString &deviceId, int seq, qint64 ts, double temperature, double humidity,
                       double light, double co2, const ActuatorState &act);
QString buildHeartbeat(const QString &deviceId, int seq, qint64 ts);
QString buildCommand(const QString &deviceId, int seq, const QString &cmd, const QJsonObject &params);
QString buildAck(const QString &deviceId, int seq, int refSeq, const QString &cmd, bool ok,
                 const QString &code, const QString &message, const ActuatorState &act);
QString buildError(const QString &deviceId, const QString &code, const QString &message);

// 解析一行报文，校验 JSON 对象及公共字段 type / device_id
bool parseLine(const QString &line, QJsonObject *out, QString *error);

// 设备侧执行控制命令（模拟器与协议测试共用），校验参数并更新执行器状态
bool applyCommand(const QJsonObject &command, ActuatorState &act, QString *code, QString *message);

QString metricDisplayName(const QString &metric);
QString actuatorSummary(const ActuatorState &a);
QString summarizeFrame(const QJsonObject &obj);
QString compactJson(const QJsonObject &obj);

// 阈值合法性校验：范围 + 上下限关系
bool validateThresholds(const ThresholdRow &t, QString *error);

} // namespace Protocol
