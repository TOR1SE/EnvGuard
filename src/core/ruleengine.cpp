#include "core/ruleengine.h"

#include <QtGlobal>

namespace {

QString alarmKey(const QString &room, const QString &metric, const QString &kind)
{
    return room + QLatin1Char('|') + metric + QLatin1Char('|') + kind;
}

QString fixed1(double v)
{
    return QString::number(v, 'f', 1);
}

} // namespace

void RuleEngine::evaluateOne(const TelemetrySample &s, const QString &metric, const QString &kind, bool raise,
                             double value, double threshold, const QString &level, const QString &message,
                             QVector<AlarmSignal> &out)
{
    const QString key = alarmKey(s.room, metric, kind);
    const bool wasActive = m_alarmActive.value(key, false);

    AlarmSignal sig;
    sig.key = key;
    sig.metric = metric;
    sig.kind = kind;
    sig.value = value;
    sig.threshold = threshold;

    if (raise) {
        const bool changed = !wasActive || m_lastLevel.value(key) != level || m_lastMessage.value(key) != message;
        m_alarmActive.insert(key, true);
        if (changed) {
            sig.active = true;
            sig.level = level;
            sig.message = message;
            m_lastLevel.insert(key, level);
            m_lastMessage.insert(key, message);
            out.append(sig);
        }
    } else if (wasActive) {
        m_alarmActive.insert(key, false);
        m_lastLevel.remove(key);
        m_lastMessage.remove(key);
        sig.active = false;
        sig.level = QString();
        sig.message = QStringLiteral("已恢复正常");
        out.append(sig);
    }
}

QVector<AlarmSignal> RuleEngine::evaluateAlarms(const TelemetrySample &s, const ThresholdRow &th)
{
    QVector<AlarmSignal> out;

    // ---- 温度 ----
    {
        const QString key = alarmKey(s.room, QStringLiteral("temperature"), QStringLiteral("high"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.temperature > th.tempHigh - kTempHysteresis; // 回差：降回上限以下 0.5℃ 才恢复
        else
            raise = s.temperature > th.tempHigh;
        const QString level = s.temperature >= th.tempHigh + 3.0 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("温度 %1℃ 超过上限 %2℃").arg(fixed1(s.temperature), fixed1(th.tempHigh));
        evaluateOne(s, QStringLiteral("temperature"), QStringLiteral("high"), raise, s.temperature, th.tempHigh,
                    level, msg, out);
    }
    {
        const QString key = alarmKey(s.room, QStringLiteral("temperature"), QStringLiteral("low"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.temperature < th.tempLow + kTempHysteresis;
        else
            raise = s.temperature < th.tempLow;
        const QString level = s.temperature <= th.tempLow - 2.0 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("温度 %1℃ 低于下限 %2℃").arg(fixed1(s.temperature), fixed1(th.tempLow));
        evaluateOne(s, QStringLiteral("temperature"), QStringLiteral("low"), raise, s.temperature, th.tempLow,
                    level, msg, out);
    }

    // ---- 湿度 ----
    {
        const QString key = alarmKey(s.room, QStringLiteral("humidity"), QStringLiteral("high"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.humidity > th.humHigh - kHumHysteresis;
        else
            raise = s.humidity > th.humHigh;
        const QString level = s.humidity >= th.humHigh + 10.0 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("湿度 %1% 超过上限 %2%").arg(fixed1(s.humidity), fixed1(th.humHigh));
        evaluateOne(s, QStringLiteral("humidity"), QStringLiteral("high"), raise, s.humidity, th.humHigh,
                    level, msg, out);
    }
    {
        const QString key = alarmKey(s.room, QStringLiteral("humidity"), QStringLiteral("low"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.humidity < th.humLow + kHumHysteresis;
        else
            raise = s.humidity < th.humLow;
        const QString level = s.humidity <= th.humLow - 10.0 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("湿度 %1% 低于下限 %2%").arg(fixed1(s.humidity), fixed1(th.humLow));
        evaluateOne(s, QStringLiteral("humidity"), QStringLiteral("low"), raise, s.humidity, th.humLow,
                    level, msg, out);
    }

    // ---- 光照（仅下限）----
    {
        const QString key = alarmKey(s.room, QStringLiteral("light"), QStringLiteral("low"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.light < th.lightLow + kLightHysteresis;
        else
            raise = s.light < th.lightLow;
        const QString level = s.light < th.lightLow * 0.5 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("光照 %1 lux 低于下限 %2 lux")
                                .arg(QString::number(qRound64(s.light))).arg(QString::number(qRound64(th.lightLow)));
        evaluateOne(s, QStringLiteral("light"), QStringLiteral("low"), raise, s.light, th.lightLow, level, msg, out);
    }

    // ---- CO2（仅上限）----
    {
        const QString key = alarmKey(s.room, QStringLiteral("co2"), QStringLiteral("high"));
        const bool active = m_alarmActive.value(key, false);
        bool raise;
        if (active)
            raise = s.co2 > th.co2High - kCo2Hysteresis;
        else
            raise = s.co2 > th.co2High;
        const QString level = s.co2 >= th.co2High + 300.0 ? QStringLiteral("critical") : QStringLiteral("warning");
        const QString msg = QStringLiteral("CO₂ 浓度 %1 ppm 超过上限 %2 ppm")
                                .arg(QString::number(qRound64(s.co2))).arg(QString::number(qRound64(th.co2High)));
        evaluateOne(s, QStringLiteral("co2"), QStringLiteral("high"), raise, s.co2, th.co2High, level, msg, out);
    }

    return out;
}

QVector<CommandProposal> RuleEngine::evaluateAuto(const TelemetrySample &s, const ThresholdRow &th, bool masterOn,
                                                  qint64 nowMs)
{
    QVector<CommandProposal> out;
    if (!masterOn || !th.autoEnabled)
        return out;

    const QString &id = s.deviceId;
    if (m_lastAutoMs.contains(id) && nowMs - m_lastAutoMs.value(id) < kAutoCooldownMs)
        return out;

    // 1) 温度 -> 风扇
    {
        const int cur = s.actuators.fanLevel;
        int desired = cur;
        if (s.temperature >= th.tempHigh + 2.0)
            desired = 3;
        else if (s.temperature >= th.tempHigh)
            desired = 2;
        else if (s.temperature <= th.tempHigh - kFanOffBand)
            desired = 0;
        // 处于 [上限-0.8, 上限) 区间时保持当前档位，避免频繁切换

        if (desired != cur) {
            CommandProposal p;
            p.deviceId = id;
            p.room = s.room;
            p.cmd = QStringLiteral("set_fan");
            p.params.insert(QStringLiteral("level"), desired);
            if (desired == 0) {
                p.reason = QStringLiteral("温度 %1℃ 回落至回差线 %2℃ 以下，关闭风扇")
                               .arg(fixed1(s.temperature), fixed1(th.tempHigh - kFanOffBand));
            } else if (desired > cur) {
                p.reason = QStringLiteral("温度 %1℃ 达到上限 %2℃，开启风扇 %3 档")
                               .arg(fixed1(s.temperature), fixed1(th.tempHigh)).arg(desired);
            } else {
                p.reason = QStringLiteral("温度 %1℃，风扇由 %2 档调整为 %3 档")
                               .arg(fixed1(s.temperature)).arg(cur).arg(desired);
            }
            out.append(p);
        }
    }

    // 2) 光照 -> 补光（只自动开灯补光，不自动关灯，避免自然光叠加导致反复开关）
    if (s.light < th.lightLow && (!s.actuators.lightOn || s.actuators.lightBrightness < 80)) {
        CommandProposal p;
        p.deviceId = id;
        p.room = s.room;
        p.cmd = QStringLiteral("set_light");
        p.params.insert(QStringLiteral("on"), true);
        p.params.insert(QStringLiteral("brightness"), 80);
        p.reason = QStringLiteral("光照 %1 lux 低于下限 %2 lux，自动开启补光 80%")
                       .arg(QString::number(qRound64(s.light)), QString::number(qRound64(th.lightLow)));
        out.append(p);
    }

    // 3) 湿度 -> 加湿器（低于下限开启，高于下限 5% 关闭）
    {
        const bool cur = s.actuators.humidifierOn;
        bool desired = cur;
        if (s.humidity <= th.humLow)
            desired = true;
        else if (s.humidity >= th.humLow + kHumOnBand)
            desired = false;

        if (desired != cur) {
            CommandProposal p;
            p.deviceId = id;
            p.room = s.room;
            p.cmd = QStringLiteral("set_humidifier");
            p.params.insert(QStringLiteral("on"), desired);
            if (desired)
                p.reason = QStringLiteral("湿度 %1% 低于下限 %2%，开启加湿")
                               .arg(fixed1(s.humidity), fixed1(th.humLow));
            else
                p.reason = QStringLiteral("湿度 %1% 回升至 %2% 以上，关闭加湿")
                               .arg(fixed1(s.humidity), fixed1(th.humLow + kHumOnBand));
            out.append(p);
        }
    }

    if (!out.isEmpty())
        m_lastAutoMs.insert(id, nowMs);
    return out;
}

void RuleEngine::resetAutoCooldown(const QString &deviceId)
{
    if (deviceId.isEmpty())
        m_lastAutoMs.clear();
    else
        m_lastAutoMs.remove(deviceId);
}

void RuleEngine::clearAlarms(const QString &room)
{
    if (room.isEmpty()) {
        m_alarmActive.clear();
        m_lastLevel.clear();
        m_lastMessage.clear();
        return;
    }
    const QString prefix = room + QLatin1Char('|');
    for (auto it = m_alarmActive.begin(); it != m_alarmActive.end();) {
        if (it.key().startsWith(prefix)) {
            m_lastLevel.remove(it.key());
            m_lastMessage.remove(it.key());
            it = m_alarmActive.erase(it);
        } else {
            ++it;
        }
    }
}

bool RuleEngine::isAlarmActive(const QString &room, const QString &metric, const QString &kind) const
{
    return m_alarmActive.value(alarmKey(room, metric, kind), false);
}
