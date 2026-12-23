#pragma once

#include "core/types.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>

class QTcpServer;
class QTcpSocket;
class QTimer;

// ---------------------------------------------------------------------------
// 设备通信管理（运行在界面线程，全部使用异步套接字，不阻塞 UI）：
//   - QTcpServer 接收模拟器/ESP32 节点连接，按行拆包并解析 JSON 报文
//   - hello 完成设备注册，telemetry/heartbeat 更新在线状态与最新数据
//   - command 下发：序号分配、应答匹配、超时重试/失败、断线清理
//   - 心跳看门狗：超过超时时间未收到报文判定离线
//   - 所有收发报文以 LogFrame 形式发出，供通信日志页面与文件日志记录
// ---------------------------------------------------------------------------
class DeviceManager : public QObject
{
    Q_OBJECT

public:
    explicit DeviceManager(QObject *parent = nullptr);
    ~DeviceManager() override;

    bool start(quint16 port, QString *error = nullptr);
    void stop();
    quint16 port() const;

    QMap<QString, DeviceInfo> devices() const { return m_devices; }
    bool deviceInfo(const QString &deviceId, DeviceInfo *out) const;
    QString roomOf(const QString &deviceId) const;
    QString deviceIdOfRoom(const QString &room) const;
    int onlineCount() const;
    int totalCount() const { return m_devices.size(); }

    // 统一命令入口：source = manual / auto；离线等情况直接以 commandFinished 返回失败
    void sendCommand(const QString &deviceId, const QString &cmd, const QJsonObject &params, const QString &source,
                     const QString &reason);

signals:
    void deviceOnlineChanged(const QString &deviceId, bool online, const QString &reason);
    void deviceUpdated(const QString &deviceId);
    void telemetryReceived(const TelemetrySample &sample);
    void frameLogged(const LogFrame &frame);
    void commandFinished(const CommandResult &result);
    void notice(const QString &text, bool error);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onSocketError();
    void onWatchdog();

private:
    struct Connection {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;
        QString deviceId;
        qint64 createdMs = 0;
        int badFrames = 0;
    };

    struct PendingCommand {
        int seq = 0;
        QString deviceId;
        QString room;
        QString cmd;
        QJsonObject params;
        QString source;
        QString reason;
        qint64 sentMs = 0;
        QTimer *timer = nullptr;
    };

    void handleLine(Connection *conn, const QByteArray &rawLine);
    void handleHello(Connection *conn, const QJsonObject &obj, const QString &raw);
    void handleTelemetry(Connection *conn, const QJsonObject &obj, const QString &raw);
    void handleHeartbeat(Connection *conn, const QJsonObject &obj, const QString &raw);
    void handleAck(Connection *conn, const QJsonObject &obj, const QString &raw);

    void rejectFrame(Connection *conn, const QString &reason, const QJsonObject &obj, const QString &raw);
    void logFrame(const QString &direction, const QString &deviceId, const QString &room, const QString &type,
                  const QString &summary, const QString &raw, bool error = false);
    void sendToSocket(Connection *conn, const QString &json);
    void markOnline(Connection *conn, qint64 now);
    void finishPending(int seq, const QString &status, const QString &message, const QString &errorCode,
                       const bool hasState, const ActuatorState &state);
    void failPendingForDevice(const QString &deviceId, const QString &message, bool logTimeout);
    void onPendingTimeout(int seq);
    Connection *connectionOfDevice(const QString &deviceId) const;

    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, Connection *> m_conns;
    QHash<QString, QTcpSocket *> m_deviceSockets;
    QHash<QString, int> m_lastSeq;
    QHash<int, PendingCommand> m_pending;
    QMap<QString, DeviceInfo> m_devices;
    QTimer *m_watchdog = nullptr;
    int m_cmdSeq = 100;
};
