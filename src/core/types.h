#pragma once

#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QVector>

// ---------------------------------------------------------------------------
// 通用数据类型：跨线程信号槽传递（网络层 / 规则层 / 数据层 / 界面层共用）
// ---------------------------------------------------------------------------

struct ActuatorState {
    int fanLevel = 0;             // 风扇档位 0=关, 1..3
    bool lightOn = false;         // 灯光开关
    int lightBrightness = 0;      // 灯光亮度 0..100
    bool humidifierOn = false;    // 加湿器开关
};

struct TelemetrySample {
    QString deviceId;
    QString room;
    qint64 ts = 0;                // 设备侧时间戳（ms）
    int seq = 0;                  // 设备报文序号（单调递增）
    double temperature = 0.0;     // ℃
    double humidity = 0.0;        // %
    double light = 0.0;           // lux
    double co2 = 0.0;             // ppm
    ActuatorState actuators;
    qint64 receivedMs = 0;        // Qt 端接收时间（ms）
};

struct DeviceInfo {
    QString deviceId;
    QString room;
    QString model;
    QString firmware;
    bool online = false;
    bool hasTelemetry = false;
    qint64 lastSeenMs = 0;
    qint64 registeredMs = 0;
    TelemetrySample latest;
};

struct ThresholdRow {
    QString room;
    double tempHigh = 28.0;
    double tempLow = 16.0;
    double humHigh = 80.0;
    double humLow = 40.0;
    double lightLow = 200.0;
    double co2High = 1000.0;
    bool autoEnabled = true;
};

struct AlarmRow {
    qint64 id = 0;
    qint64 ts = 0;
    qint64 ackedAt = 0;
    qint64 resolvedAt = 0;
    QString room;
    QString deviceId;
    QString metric;    // temperature / humidity / light / co2
    QString kind;      // high / low
    QString level;     // warning / critical
    QString message;
    QString status;    // active / acked / resolved
    double value = 0.0;
    double threshold = 0.0;
};

struct TelemetryRow {
    qint64 id = 0;
    qint64 ts = 0;
    QString room;
    QString deviceId;
    double temperature = 0.0;
    double humidity = 0.0;
    double light = 0.0;
    double co2 = 0.0;
};

struct CommandRow {
    qint64 id = 0;
    qint64 ts = 0;
    qint64 ackedTs = 0;
    QString room;
    QString deviceId;
    QString cmd;
    QString paramsJson;
    QString source;    // manual / auto
    QString reason;    // 自动策略触发原因 / 手动操作
    QString status;    // pending / ok / failed / timeout
    QString message;
    int latencyMs = -1;
};

struct CommandResult {
    qint64 ts = 0;
    qint64 ackedTs = 0;
    QString deviceId;
    QString room;
    QString cmd;
    QJsonObject params;
    QString source;    // manual / auto
    QString reason;    // 自动策略触发原因 / 手动操作
    QString status;    // ok / failed / timeout
    QString message;
    int latencyMs = -1;
};

struct LogFrame {
    qint64 timeMs = 0;
    QString direction; // "up" 设备→Qt, "down" Qt→设备
    QString deviceId;
    QString room;
    QString type;      // hello / telemetry / heartbeat / ack / command / error
    QString summary;
    QString raw;
    bool error = false;
};

Q_DECLARE_METATYPE(ActuatorState)
Q_DECLARE_METATYPE(TelemetrySample)
Q_DECLARE_METATYPE(DeviceInfo)
Q_DECLARE_METATYPE(ThresholdRow)
Q_DECLARE_METATYPE(AlarmRow)
Q_DECLARE_METATYPE(TelemetryRow)
Q_DECLARE_METATYPE(CommandRow)
Q_DECLARE_METATYPE(CommandResult)
Q_DECLARE_METATYPE(LogFrame)
Q_DECLARE_METATYPE(QVector<ThresholdRow>)
Q_DECLARE_METATYPE(QVector<AlarmRow>)
Q_DECLARE_METATYPE(QVector<TelemetryRow>)
Q_DECLARE_METATYPE(QVector<CommandRow>)
Q_DECLARE_METATYPE(QVector<LogFrame>)
