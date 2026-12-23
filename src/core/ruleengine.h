#pragma once

#include "core/types.h"
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>

// ---------------------------------------------------------------------------
// 规则引擎（纯逻辑、不依赖数据库与界面，便于单元测试）：
//   1) 告警评估：阈值判定 + 回差防抖 + 告警升级
//   2) 自动调节策略：根据当前环境与执行器状态给出建议下发的命令
// ---------------------------------------------------------------------------

struct AlarmSignal {
    QString key;        // room|metric|kind
    QString metric;     // temperature / humidity / light / co2
    QString kind;       // high / low
    QString level;      // warning / critical
    bool active = false;
    double value = 0.0;
    double threshold = 0.0;
    QString message;
};

struct CommandProposal {
    QString deviceId;
    QString room;
    QString cmd;
    QJsonObject params;
    QString reason;
};

class RuleEngine
{
public:
    // 历史有效值（回差）常量
    static constexpr double kTempHysteresis = 0.5;
    static constexpr double kHumHysteresis = 5.0;
    static constexpr double kLightHysteresis = 30.0;
    static constexpr double kCo2Hysteresis = 50.0;
    static constexpr double kFanOffBand = 0.8;   // 自动策略：低于上限 0.8℃ 才关风扇
    static constexpr double kHumOnBand = 5.0;    // 自动策略：高于下限 5% 才关加湿器
    static constexpr int kAutoCooldownMs = 2000;

    // 评估一次遥测，返回发生变化的告警信号（新触发 / 升级 / 更新 / 恢复）
    QVector<AlarmSignal> evaluateAlarms(const TelemetrySample &s, const ThresholdRow &th);

    // 根据自动策略给出需要下发的命令（未开启自动、冷却中等情况返回空）
    QVector<CommandProposal> evaluateAuto(const TelemetrySample &s, const ThresholdRow &th, bool masterOn,
                                          qint64 nowMs);

    // 自动模式/阈值变化后清除冷却，让策略立即生效
    void resetAutoCooldown(const QString &deviceId = QString());
    void clearAlarms(const QString &room = QString());

    bool isAlarmActive(const QString &room, const QString &metric, const QString &kind) const;

private:
    void evaluateOne(const TelemetrySample &s, const QString &metric, const QString &kind, bool raise, double value,
                     double threshold, const QString &level, const QString &message, QVector<AlarmSignal> &out);

    QHash<QString, bool> m_alarmActive;
    QHash<QString, QString> m_lastLevel;
    QHash<QString, QString> m_lastMessage;
    QHash<QString, qint64> m_lastAutoMs;
};
