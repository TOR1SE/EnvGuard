#pragma once

#include "core/types.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QTcpSocket;
class QTimer;

// ---------------------------------------------------------------------------
// 单个模拟环境节点（一个房间一台 ESP32 节点）：
//   - 通过 TCP 连接 Qt 服务端，发送 hello / telemetry / heartbeat
//   - 按简单物理模型演化温度、湿度、光照、CO2（受风扇/灯光/加湿器影响）
//   - 收到 command 后校验参数、更新执行器状态并延迟回复 ack
//   - 断线后自动重连
// ---------------------------------------------------------------------------
class SimDevice : public QObject
{
    Q_OBJECT

public:
    struct Profile {
        QString deviceId;
        QString room;
        QString model = QStringLiteral("ESP32-C3-Sim");
        double ambientTemp = 26.0;
        double initTemp = 26.0;
        double ambientHum = 55.0;
        double initHum = 55.0;
        double baseLux = 300.0;
        double initLux = 300.0;
        double ambientCo2 = 650.0;
        double initCo2 = 650.0;
        bool cookingScenario = false; // 厨房烹饪场景：CO2 短时升高后回落
    };

    SimDevice(const Profile &profile, const QString &host, quint16 port, int periodMs, int heartbeatMs,
              bool scenarioEnabled, QObject *parent = nullptr);

    void start();
    QString room() const { return m_profile.room; }
    QString deviceId() const { return m_profile.deviceId; }

signals:
    void logLine(const QString &line);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError();
    void tryReconnect();
    void sendTelemetry();
    void sendHeartbeat();

private:
    void log(const QString &message);
    void sendRaw(const QString &json);
    void handleLine(const QString &line);
    void handleCommand(const QJsonObject &obj);
    double elapsedSec() const;
    void stepPhysics();

    Profile m_profile;
    QString m_host;
    quint16 m_port = 9527;
    int m_periodMs = 1200;
    int m_heartbeatMs = 3000;
    bool m_scenarioEnabled = true;

    QTcpSocket *m_socket = nullptr;
    QTimer *m_telemetryTimer = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QByteArray m_buffer;
    int m_seq = 0;
    ActuatorState m_act;
    double m_temp = 26.0;
    double m_hum = 55.0;
    double m_lux = 300.0;
    double m_co2 = 650.0;
    double m_luxNoise = 0.0;
    QElapsedTimer m_clock;
    bool m_reconnectPending = false;
};
