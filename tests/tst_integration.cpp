#include <QtTest>

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

#include "core/protocol.h"
#include "data/engine.h"
#include "ui/alarmpage.h"
#include "ui/mainwindow.h"
#include "ui/overviewpage.h"
#include "ui/roompage.h"
#include "ui/strategypage.h"
#include "ui/theme.h"

namespace {

int g_connSeq = 0;

bool waitFor(const std::function<bool()> &pred, int timeoutMs = 3000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (pred())
            return true;
        QTest::qWait(30);
    }
    return pred();
}

QVector<QVariantMap> dbQuery(const QString &dbPath, const QString &sql, const QVariantList &binds = {})
{
    QVector<QVariantMap> rows;
    const QString conn = QStringLiteral("tst_ro_%1").arg(++g_connSeq);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        if (db.open()) {
            QSqlQuery q(db);
            q.prepare(sql);
            for (const QVariant &b : binds)
                q.addBindValue(b);
            if (q.exec()) {
                while (q.next()) {
                    QVariantMap m;
                    const QSqlRecord rec = q.record();
                    for (int i = 0; i < rec.count(); ++i)
                        m.insert(rec.fieldName(i), q.value(i));
                    rows.append(m);
                }
            } else {
                qWarning() << "dbQuery failed:" << q.lastError().text() << sql;
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return rows;
}

QVariant dbScalar(const QString &dbPath, const QString &sql, const QVariantList &binds = {})
{
    const QVector<QVariantMap> rows = dbQuery(dbPath, sql, binds);
    if (rows.isEmpty() || rows.first().isEmpty())
        return QVariant();
    return rows.first().constBegin().value();
}

bool dbExec(const QString &dbPath, const QString &sql, const QVariantList &binds = {})
{
    const QString conn = QStringLiteral("tst_rw_%1").arg(++g_connSeq);
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        if (db.open()) {
            QSqlQuery q(db);
            q.prepare(sql);
            for (const QVariant &b : binds)
                q.addBindValue(b);
            ok = q.exec();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return ok;
}

void registerTypes()
{
    qRegisterMetaType<ActuatorState>("ActuatorState");
    qRegisterMetaType<TelemetrySample>("TelemetrySample");
    qRegisterMetaType<DeviceInfo>("DeviceInfo");
    qRegisterMetaType<ThresholdRow>("ThresholdRow");
    qRegisterMetaType<AlarmRow>("AlarmRow");
    qRegisterMetaType<TelemetryRow>("TelemetryRow");
    qRegisterMetaType<CommandRow>("CommandRow");
    qRegisterMetaType<CommandResult>("CommandResult");
    qRegisterMetaType<LogFrame>("LogFrame");
    qRegisterMetaType<QVector<ThresholdRow>>("QVector<ThresholdRow>");
    qRegisterMetaType<QVector<AlarmRow>>("QVector<AlarmRow>");
    qRegisterMetaType<QVector<TelemetryRow>>("QVector<TelemetryRow>");
    qRegisterMetaType<QVector<CommandRow>>("QVector<CommandRow>");
    qRegisterMetaType<QVector<LogFrame>>("QVector<LogFrame>");
}

QJsonObject makeState(int fan, bool lightOn, int brightness, bool humOn)
{
    return QJsonObject{
        {QStringLiteral("fan"), QJsonObject{{QStringLiteral("on"), fan > 0}, {QStringLiteral("level"), fan}}},
        {QStringLiteral("light"),
         QJsonObject{{QStringLiteral("on"), lightOn}, {QStringLiteral("brightness"), lightOn ? brightness : 0}}},
        {QStringLiteral("humidifier"), QJsonObject{{QStringLiteral("on"), humOn}}}};
}

// 测试用假设备：通过真实 TCP 套接字与客户端通信
class FakeDevice : public QObject
{
    Q_OBJECT

public:
    FakeDevice(quint16 port, const QString &deviceId, const QString &room)
        : m_deviceId(deviceId)
        , m_room(room)
    {
        m_sock = new QTcpSocket(this);
        connect(m_sock, &QTcpSocket::readyRead, this, [this]() {
            m_buf.append(m_sock->readAll());
            int idx;
            while ((idx = m_buf.indexOf('\n')) >= 0) {
                const QByteArray raw = m_buf.left(idx);
                m_buf.remove(0, idx + 1);
                QJsonParseError pe;
                const QJsonDocument d = QJsonDocument::fromJson(raw, &pe);
                if (pe.error == QJsonParseError::NoError && d.isObject())
                    m_inbox.append(d.object());
            }
        });
        m_sock->connectToHost(QHostAddress::LocalHost, port);
    }

    bool connected() const { return m_sock->state() == QAbstractSocket::ConnectedState; }

    void sendRaw(const QByteArray &data)
    {
        m_sock->write(data);
        m_sock->flush();
    }

    void send(const QJsonObject &o)
    {
        sendRaw(QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
    }

    void hello()
    {
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("hello"));
        o.insert(QStringLiteral("device_id"), m_deviceId);
        o.insert(QStringLiteral("room"), m_room);
        o.insert(QStringLiteral("model"), QStringLiteral("FakeDevice-QtTest"));
        o.insert(QStringLiteral("fw"), QStringLiteral("0.9-test"));
        send(o);
    }

    int telemetry(double temp, double hum, double light, double co2, int fan = 0, bool lightOn = false,
                  int brightness = 0, bool humOn = false)
    {
        ++m_seq;
        QJsonObject data{{QStringLiteral("temperature"), temp},
                         {QStringLiteral("humidity"), hum},
                         {QStringLiteral("light"), light},
                         {QStringLiteral("co2"), co2}};
        QJsonObject o{{QStringLiteral("type"), QStringLiteral("telemetry")},
                      {QStringLiteral("device_id"), m_deviceId},
                      {QStringLiteral("seq"), m_seq},
                      {QStringLiteral("ts"), double(QDateTime::currentMSecsSinceEpoch())},
                      {QStringLiteral("data"), data},
                      {QStringLiteral("actuators"), makeState(fan, lightOn, brightness, humOn)}};
        send(o);
        return m_seq;
    }

    void ack(const QJsonObject &cmd, bool ok, const QString &code, const QString &message, int fan = 0,
             bool lightOn = false, int brightness = 0, bool humOn = false)
    {
        ++m_seq;
        QJsonObject o{{QStringLiteral("type"), QStringLiteral("ack")},
                      {QStringLiteral("device_id"), m_deviceId},
                      {QStringLiteral("seq"), m_seq},
                      {QStringLiteral("ref_seq"), cmd.value(QStringLiteral("seq")).toInt()},
                      {QStringLiteral("cmd"), cmd.value(QStringLiteral("cmd")).toString()},
                      {QStringLiteral("status"), ok ? QStringLiteral("ok") : QStringLiteral("error")},
                      {QStringLiteral("code"), code},
                      {QStringLiteral("message"), message},
                      {QStringLiteral("ts"), double(QDateTime::currentMSecsSinceEpoch())},
                      {QStringLiteral("state"), makeState(fan, lightOn, brightness, humOn)}};
        send(o);
    }

    QJsonObject waitCommand(const QString &cmd, int timeoutMs = 3000)
    {
        QJsonObject found;
        waitFor(
            [&]() {
                for (int i = 0; i < m_inbox.size(); ++i) {
                    const QJsonObject o = m_inbox.at(i);
                    if (o.value(QStringLiteral("type")).toString() == QLatin1String("command")
                        && o.value(QStringLiteral("cmd")).toString() == cmd) {
                        found = o;
                        m_inbox.removeAt(i);
                        return true;
                    }
                }
                return false;
            },
            timeoutMs);
        return found;
    }

    void clearInbox() { m_inbox.clear(); }

    void closeConnection()
    {
        m_sock->disconnectFromHost();
    }

private:
    QString m_deviceId;
    QString m_room;
    QTcpSocket *m_sock = nullptr;
    QByteArray m_buf;
    QVector<QJsonObject> m_inbox;
    int m_seq = 0;
};

} // namespace

class TestIntegration : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void guiWorkflow();
    void csvExportAndValidation();
    void restartRecovery();
    void queryAndFilter();
    void cleanupTestCase();

private:
    QTemporaryDir *m_dir = nullptr;
};

void TestIntegration::initTestCase()
{
    registerTypes();
    Theme::apply(*qApp);
    m_dir = new QTemporaryDir;
    QVERIFY(m_dir->isValid());
}

void TestIntegration::cleanupTestCase()
{
    delete m_dir;
    m_dir = nullptr;
}

void TestIntegration::guiWorkflow()
{
    const QString dbPath = m_dir->filePath(QStringLiteral("gui.db"));
    MainWindow w(dbPath, 0);
    w.move(-4000, -4000);
    w.show();
    QVERIFY(w.serverListening());
    const quint16 port = w.serverPort();
    QVERIFY(port > 0);

    // 等待数据引擎在独立线程中完成初始化并预置 4 个默认房间阈值
    QVERIFY2(waitFor([&]() { return dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM thresholds")).toInt() == 4; },
                     6000),
             "数据库引擎未在 6 秒内完成初始化");

    RoomPage *room = w.findChild<RoomPage *>();
    StrategyPage *strategy = w.findChild<StrategyPage *>();
    AlarmPage *alarm = w.findChild<AlarmPage *>();
    QVERIFY(room && strategy && alarm);
    ThresholdModel *thModel = strategy->findChild<ThresholdModel *>();
    QVERIFY(thModel);

    // ---------- 1) 设备接入 + 舒适数据 ----------
    FakeDevice dev(port, QStringLiteral("env-ui-01"), QStringLiteral("客厅"));
    QVERIFY(waitFor([&]() { return dev.connected(); }, 2000));
    dev.hello();
    QTest::qWait(150);
    dev.telemetry(25.0, 55.0, 400.0, 600.0);
    QVERIFY2(waitFor([&]() { return dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM telemetry WHERE device_id='env-ui-01'")).toInt() == 1; }),
             "首条遥测未入库");
    QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT room FROM telemetry WHERE device_id='env-ui-01'")).toString(),
             QStringLiteral("客厅"));

    // ---------- 2) 界面手动控制：关闭客厅自动 -> 风扇 3 档 -> ack -> 成功反馈 ----------
    QMetaObject::invokeMethod(room, "selectRoom", Q_ARG(QString, QStringLiteral("客厅")));
    QMetaObject::invokeMethod(room, "setRoomAuto", Q_ARG(bool, false));
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath, QStringLiteral("SELECT auto_enabled FROM thresholds WHERE room='客厅'")).toInt() == 0;
             }),
             "房间自动开关未写入数据库");
    QTest::qWait(150);

    dev.clearInbox();
    QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 3));
    QJsonObject cmd = dev.waitCommand(QStringLiteral("set_fan"), 2000);
    QVERIFY2(!cmd.isEmpty(), "未收到手动下发的 set_fan 命令");
    QCOMPARE(cmd.value(QStringLiteral("params")).toObject().value(QStringLiteral("level")).toInt(), 3);
    dev.ack(cmd, true, QString(), QStringLiteral("风扇已设为 3 档"), 3, false, 0, false);
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath,
                                 QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-01' AND cmd='set_fan' "
                                                "AND source='manual' AND status='ok' AND params LIKE '%\"level\":3%'"))
                            .toInt()
                        == 1;
             }),
             "手动命令成功记录未入库");
    const QVariant latency = dbScalar(dbPath,
                                      QStringLiteral("SELECT latency_ms FROM commands WHERE device_id='env-ui-01' "
                                                     "AND source='manual' AND status='ok' LIMIT 1"));
    QVERIFY(latency.isValid() && latency.toInt() >= 0);
    QTest::qWait(150);
    auto *feedback = room->findChild<QLabel *>(QStringLiteral("bigFeedback"));
    QVERIFY(feedback);
    QCOMPARE(feedback->property("state").toString(), QStringLiteral("ok"));
    QVERIFY2(feedback->text().contains(QStringLiteral("已执行")) && feedback->text().contains(QStringLiteral("3 档")),
             qPrintable(feedback->text()));

    // ---------- 3) 设备返回参数错误 -> 指令记失败，界面红色反馈 ----------
    dev.clearInbox();
    QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 2));
    cmd = dev.waitCommand(QStringLiteral("set_fan"), 2000);
    QVERIFY(!cmd.isEmpty());
    dev.ack(cmd, false, QStringLiteral("INVALID_PARAM"), QStringLiteral("风扇档位需为 0–3 的整数"));
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath,
                                 QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-01' "
                                                "AND source='manual' AND status='failed' AND message LIKE '%INVALID_PARAM%'"))
                            .toInt()
                        == 1;
             }),
             "参数错误应答未记为 failed");
    QTest::qWait(150);
    QCOMPARE(feedback->property("state").toString(), QStringLiteral("error"));
    QVERIFY(feedback->text().contains(QStringLiteral("执行失败")));

    // ---------- 4) 设备不回应答 -> 3 秒超时 ----------
    dev.clearInbox();
    QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 1));
    cmd = dev.waitCommand(QStringLiteral("set_fan"), 2000);
    QVERIFY(!cmd.isEmpty());
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath,
                                 QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-01' "
                                                "AND source='manual' AND status='timeout'"))
                            .toInt()
                        == 1;
             },
                     5000),
             "命令超时记录未入库");
    QTest::qWait(150);
    QCOMPARE(feedback->property("state").toString(), QStringLiteral("error"));
    QVERIFY(feedback->text().contains(QStringLiteral("应答超时")));

    // ---------- 5) 设备断线 -> 界面切换离线、控制锁定、不再产生新指令 ----------
    const int cmdCountBeforeOffline =
        dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-01'")).toInt();
    dev.closeConnection();
    auto *pill = room->findChild<QLabel *>(QStringLiteral("pill"));
    QVERIFY(pill);
    QVERIFY2(waitFor([&]() { return pill->text().contains(QStringLiteral("离线")); }, 3000),
             "设备断开后界面未在 3 秒内切换为离线");
    QTest::qWait(100);
    bool fanButtonsDisabled = true;
    for (QPushButton *b : room->findChildren<QPushButton *>()) {
        if (b->text() == QLatin1String("1 档") || b->text() == QLatin1String("2 档"))
            fanButtonsDisabled = fanButtonsDisabled && !b->isEnabled();
    }
    QVERIFY2(fanButtonsDisabled, "设备离线后风扇按钮应被禁用");
    QMetaObject::invokeMethod(room, "triggerFan", Q_ARG(int, 0)); // 离线状态下被界面拦截
    QTest::qWait(250);
    QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-01'")).toInt(),
             cmdCountBeforeOffline);

    // ---------- 6) 新房间设备：自动策略闭环 + 告警确认 ----------
    FakeDevice dev2(port, QStringLiteral("env-ui-02"), QStringLiteral("测试Z"));
    QVERIFY(waitFor([&]() { return dev2.connected(); }, 2000));
    dev2.hello();
    dev2.telemetry(25.0, 55.0, 400.0, 600.0);
    QVERIFY(waitFor([&]() {
        return dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM telemetry WHERE device_id='env-ui-02'")).toInt() == 1;
    }));
    dev2.clearInbox();
    dev2.telemetry(29.6, 55.0, 400.0, 600.0, 0);
    QJsonObject autoCmd = dev2.waitCommand(QStringLiteral("set_fan"), 3000);
    QVERIFY2(!autoCmd.isEmpty(), "自动策略未下发 set_fan");
    QCOMPARE(autoCmd.value(QStringLiteral("params")).toObject().value(QStringLiteral("level")).toInt(), 2);
    dev2.ack(autoCmd, true, QString(), QStringLiteral("风扇已设为 2 档"), 2, false, 0, false);
    QVERIFY(waitFor([&]() {
        return dbScalar(dbPath,
                        QStringLiteral("SELECT COUNT(*) FROM commands WHERE device_id='env-ui-02' AND source='auto' "
                                       "AND status='ok' AND cmd='set_fan'"))
                   .toInt()
               == 1;
    }));
    QVERIFY(waitFor([&]() {
        return dbScalar(dbPath,
                        QStringLiteral("SELECT COUNT(*) FROM alarms WHERE room='测试Z' AND metric='temperature' "
                                       "AND status='active'"))
                   .toInt()
               == 1;
    }));
    const QString reason = dbScalar(dbPath, QStringLiteral("SELECT reason FROM commands WHERE device_id='env-ui-02' "
                                                          "AND source='auto' AND status='ok' LIMIT 1"))
                               .toString();
    QVERIFY2(reason.contains(QStringLiteral("29.6")) && reason.contains(QStringLiteral("2 档")), qPrintable(reason));

    // 告警中心确认告警
    QMetaObject::invokeMethod(&w, "gotoPage", Q_ARG(int, 3));
    QTest::qWait(400);
    QMetaObject::invokeMethod(alarm, "ackFirstActive", Qt::DirectConnection);
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath,
                                 QStringLiteral("SELECT COUNT(*) FROM alarms WHERE room='测试Z' AND status='acked'"))
                            .toInt()
                        == 1;
             }),
             "告警确认状态未写入数据库");

    // ---------- 7) 阈值配置：非法值拒绝，合法值保存 ----------
    QVERIFY2(waitFor([&]() {
                 for (const ThresholdRow &r : thModel->rows()) {
                     if (r.room == QStringLiteral("测试Z"))
                         return true;
                 }
                 return false;
             }),
             "策略表未包含新房间行");
    const QVector<ThresholdRow> rows = thModel->rows();
    int zRow = -1;
    for (int i = 0; i < rows.size(); ++i) {
        if (rows[i].room == QStringLiteral("测试Z"))
            zRow = i;
    }
    QVERIFY2(zRow >= 0, "策略表未包含新房间行");
    const QModelIndex highIdx = thModel->index(zRow, ThresholdModel::ColTempHigh);
    QSignalSpy rejectSpy(thModel, &ThresholdModel::editRejected);
    QVERIFY2(!thModel->setData(highIdx, 17.0, Qt::EditRole), "非法阈值（上限 17 < 下限 16 + 1）应被拒绝");
    QCOMPARE(rejectSpy.count(), 1);
    QCOMPARE(thModel->data(highIdx, Qt::DisplayRole).toString(), QStringLiteral("28.0"));
    QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='测试Z'")).toDouble(), 28.0);

    QVERIFY(thModel->setData(highIdx, 30.0, Qt::EditRole));
    QVERIFY2(waitFor([&]() {
                 return qFuzzyCompare(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='测试Z'")).toDouble(), 30.0);
             }),
             "合法阈值未写入数据库");
    // 总开关关闭：写入 settings 并停止自动调节
    QMetaObject::invokeMethod(&w, "onMasterToggleRequested", Qt::DirectConnection, Q_ARG(bool, false));
    QVERIFY2(waitFor([&]() {
                 return dbScalar(dbPath, QStringLiteral("SELECT value FROM settings WHERE key='auto_master'")).toString()
                        == QLatin1String("0");
             }),
             "自动调节总开关状态未持久化");

    dev2.closeConnection();
    w.close();
    QTest::qWait(300);
}

void TestIntegration::csvExportAndValidation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("csv.db"));

    Engine eng;
    QSignalSpy initSpy(&eng, &Engine::initialized);
    QSignalSpy exportSpy(&eng, &Engine::exportFinished);
    QSignalSpy saveSpy(&eng, &Engine::thresholdSaved);
    eng.initialize(dbPath);
    QCOMPARE(initSpy.count(), 1);
    QVERIFY(initSpy.first().at(0).toBool());

    TelemetrySample s;
    s.deviceId = QStringLiteral("env-csv-01");
    s.room = QStringLiteral("客厅");
    s.seq = 1;
    s.ts = QDateTime::currentMSecsSinceEpoch();
    s.receivedMs = s.ts;
    s.temperature = 26.54;
    s.humidity = 58.24;
    s.light = 420.0;
    s.co2 = 650.0;
    eng.ingestTelemetry(s);

    CommandResult r;
    r.ts = s.ts;
    r.ackedTs = s.ts + 50;
    r.deviceId = s.deviceId;
    r.room = s.room;
    r.cmd = QStringLiteral("set_fan");
    r.params = QJsonObject{{QStringLiteral("level"), 2}};
    r.source = QStringLiteral("auto");
    r.reason = QStringLiteral("温度 28.6℃ 达到上限 28.0℃，开启风扇 2 档");
    r.status = QStringLiteral("ok");
    r.message = QStringLiteral("风扇已设为 2 档");
    r.latencyMs = 50;
    eng.recordCommandResult(r);

    // 环境采样 CSV
    const QString teleCsv = dir.filePath(QStringLiteral("telemetry.csv"));
    eng.exportTelemetryCsv(QStringLiteral("客厅"), 0, teleCsv);
    QCOMPARE(exportSpy.count(), 1);
    QVERIFY(exportSpy.last().at(1).toBool());
    QCOMPARE(exportSpy.last().at(3).toInt(), 1);
    QFile f(teleCsv);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QByteArray content = f.readAll();
    f.close();
    QVERIFY(content.startsWith("\xEF\xBB\xBF"));
    const QString teleText = QString::fromUtf8(content);
    QVERIFY2(teleText.contains(QStringLiteral("时间,房间,设备ID,温度(℃),湿度(%),光照(lux),CO₂(ppm)")), qPrintable(teleText));
    QVERIFY(teleText.contains(QStringLiteral("env-csv-01")));
    QVERIFY(teleText.contains(QStringLiteral("26.5")));
    QVERIFY(teleText.contains(QStringLiteral("58.2")));

    // 控制记录 CSV（参数含引号/逗号，验证转义）
    const QString cmdCsv = dir.filePath(QStringLiteral("commands.csv"));
    eng.exportCommandsCsv(QString(), 0, cmdCsv);
    QCOMPARE(exportSpy.count(), 2);
    QVERIFY(exportSpy.last().at(1).toBool());
    QFile cf(cmdCsv);
    QVERIFY(cf.open(QIODevice::ReadOnly));
    const QString cmdText = QString::fromUtf8(cf.readAll());
    cf.close();
    QVERIFY(cmdText.contains(QStringLiteral("指令,参数,来源,结果")));
    QVERIFY(cmdText.contains(QStringLiteral("\"{\"\"level\"\":2}\"")));
    QVERIFY(cmdText.contains(QStringLiteral("自动策略")));
    QVERIFY(cmdText.contains(QStringLiteral("已执行")));
    QVERIFY(cmdText.contains(QStringLiteral("风扇已设为 2 档")));

    // 告警 CSV（先生成一条告警）
    TelemetrySample hot = s;
    hot.seq = 2;
    hot.temperature = 30.2;
    eng.ingestTelemetry(hot);
    const QString alarmCsv = dir.filePath(QStringLiteral("alarms.csv"));
    eng.exportAlarmsCsv(alarmCsv);
    QFile af(alarmCsv);
    QVERIFY(af.open(QIODevice::ReadOnly));
    const QString alarmText = QString::fromUtf8(af.readAll());
    af.close();
    QVERIFY(alarmText.contains(QStringLiteral("时间,房间,指标,类型,级别")));
    QVERIFY(alarmText.contains(QStringLiteral("温度")));
    QVERIFY(alarmText.contains(QStringLiteral("超上限")));
    QVERIFY(alarmText.contains(QStringLiteral("警告")));

    // 引擎阈值校验：非法阈值被拒绝且不写库
    ThresholdRow bad;
    bad.room = QStringLiteral("客厅");
    bad.tempLow = 30.0;
    bad.tempHigh = 28.0;
    eng.updateThreshold(bad);
    QCOMPARE(saveSpy.count(), 1);
    QVERIFY(!saveSpy.last().at(0).toBool());
    QVERIFY(saveSpy.last().at(1).toString().contains(QStringLiteral("温度")));
    QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='客厅'")).toDouble(), 28.0);

    // 合法阈值保存成功
    ThresholdRow good;
    good.room = QStringLiteral("客厅");
    good.tempHigh = 29.0;
    eng.updateThreshold(good);
    QCOMPARE(saveSpy.count(), 2);
    QVERIFY(saveSpy.last().at(0).toBool());
    QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='客厅'")).toDouble(), 29.0);

    eng.shutdown();
}

void TestIntegration::restartRecovery()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("restart.db"));
    const qint64 base = 1797995000000LL;
    {
        Engine e1;
        QSignalSpy initSpy(&e1, &Engine::initialized);
        e1.initialize(dbPath);
        QVERIFY(initSpy.first().at(0).toBool());

        TelemetrySample hot;
        hot.deviceId = QStringLiteral("env-r-01");
        hot.room = QStringLiteral("客厅");
        hot.seq = 1;
        hot.ts = base;
        hot.receivedMs = base;
        hot.temperature = 30.2;
        hot.humidity = 55.0;
        hot.light = 400.0;
        hot.co2 = 700.0;
        e1.ingestTelemetry(hot);

        ThresholdRow th;
        th.room = QStringLiteral("客厅");
        th.tempHigh = 29.5;
        e1.updateThreshold(th);

        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM alarms WHERE status='active'")).toInt(), 1);
        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='客厅'")).toDouble(), 29.5);
        e1.shutdown();
    }
    // 模拟上次运行异常退出遗留的挂起指令
    QVERIFY(dbExec(dbPath,
                   QStringLiteral("INSERT INTO commands(ts, room, device_id, cmd, params, source, reason, status, message, "
                                  "latency_ms) VALUES(?,?,?,?,?,?,?,?,?,?)"),
                   {base, QStringLiteral("客厅"), QStringLiteral("env-r-01"), QStringLiteral("set_fan"),
                    QStringLiteral("{\"level\":2}"), QStringLiteral("auto"), QStringLiteral("遗留指令"),
                    QStringLiteral("pending"), QString(), -1}));
    {
        Engine e2;
        QSignalSpy initSpy(&e2, &Engine::initialized);
        e2.initialize(dbPath);
        QVERIFY(initSpy.first().at(0).toBool());
        // 上次遗留的未恢复告警应归档为 resolved，不再计入未恢复数量
        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT COUNT(*) FROM alarms WHERE status IN ('active','acked')")).toInt(), 0);
        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT status FROM alarms ORDER BY id LIMIT 1")).toString(),
                 QStringLiteral("resolved"));
        QVERIFY(dbScalar(dbPath, QStringLiteral("SELECT message FROM alarms ORDER BY id LIMIT 1")).toString().contains(
            QStringLiteral("启动时归档")));
        // 遗留的挂起指令应标记为 timeout
        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT status FROM commands WHERE cmd='set_fan'")).toString(),
                 QStringLiteral("timeout"));
        QVERIFY(dbScalar(dbPath, QStringLiteral("SELECT message FROM commands WHERE cmd='set_fan'")).toString().contains(
            QStringLiteral("服务重启")));
        // 阈值修改在重启后保留
        QCOMPARE(dbScalar(dbPath, QStringLiteral("SELECT temp_high FROM thresholds WHERE room='客厅'")).toDouble(), 29.5);
        e2.shutdown();
    }
}

void TestIntegration::queryAndFilter()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("query.db"));
    const qint64 base = 1797996000000LL;

    Engine e;
    QSignalSpy teleSpy(&e, &Engine::telemetryLoaded);
    QSignalSpy alarmSpy(&e, &Engine::alarmsLoaded);
    QSignalSpy cmdSpy(&e, &Engine::commandsLoaded);
    e.initialize(dbPath);
    QCOMPARE(teleSpy.count(), 0);

    auto mk = [](const QString &id, const QString &room, qint64 ts, double temp) {
        TelemetrySample s;
        s.deviceId = id;
        s.room = room;
        s.seq = 1;
        s.ts = ts;
        s.receivedMs = ts;
        s.temperature = temp;
        s.humidity = 55.0;
        s.light = 400.0;
        s.co2 = 600.0;
        return s;
    };
    e.ingestTelemetry(mk(QStringLiteral("env-q-01"), QStringLiteral("客厅"), base + 1000, 25.0));
    e.ingestTelemetry(mk(QStringLiteral("env-q-01"), QStringLiteral("客厅"), base + 2000, 25.5));
    e.ingestTelemetry(mk(QStringLiteral("env-q-01"), QStringLiteral("客厅"), base + 3000, 29.8)); // 触发温度告警
    e.ingestTelemetry(mk(QStringLiteral("env-q-02"), QStringLiteral("主卧"), base + 1500, 24.0));
    e.ingestTelemetry(mk(QStringLiteral("env-q-02"), QStringLiteral("主卧"), base + 2500, 24.5));

    auto addCmd = [&](const QString &room, const QString &source, const QString &status, qint64 ts) {
        CommandResult r;
        r.ts = ts;
        r.ackedTs = status == QLatin1String("ok") ? ts + 40 : 0;
        r.room = room;
        r.deviceId = room == QLatin1String("客厅") ? QStringLiteral("env-q-01") : QStringLiteral("env-q-02");
        r.cmd = QStringLiteral("set_fan");
        r.params = QJsonObject{{QStringLiteral("level"), 2}};
        r.source = source;
        r.reason = QStringLiteral("测试原因");
        r.status = status;
        r.message = status == QLatin1String("ok") ? QStringLiteral("风扇已设为 2 档") : QStringLiteral("执行失败");
        r.latencyMs = status == QLatin1String("ok") ? 40 : -1;
        e.recordCommandResult(r);
    };
    addCmd(QStringLiteral("客厅"), QStringLiteral("manual"), QStringLiteral("ok"), base + 1000);
    addCmd(QStringLiteral("客厅"), QStringLiteral("auto"), QStringLiteral("failed"), base + 2000);
    addCmd(QStringLiteral("主卧"), QStringLiteral("auto"), QStringLiteral("ok"), base + 2500);

    // ---- 遥测查询：按房间与起始时间过滤 ----
    e.queryTelemetry(QStringLiteral("客厅"), base + 1500, 10);
    QCOMPARE(teleSpy.count(), 1);
    {
        const auto rows = teleSpy.last().at(0).value<QVector<TelemetryRow>>();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(teleSpy.last().at(1).toInt(), 2);
        QCOMPARE(rows.first().temperature, 29.8);
        QVERIFY(rows.first().ts > rows.last().ts);
    }
    // ---- 全房间分页：limit=2，总数 5，时间倒序 ----
    e.queryTelemetry(QString(), 0, 2);
    {
        const auto rows = teleSpy.last().at(0).value<QVector<TelemetryRow>>();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(teleSpy.last().at(1).toInt(), 5);
        QCOMPARE(rows.first().room, QStringLiteral("客厅")); // 最新一条为 base+3000 的客厅数据
        QCOMPARE(rows.first().temperature, 29.8);
        QCOMPARE(rows.last().room, QStringLiteral("主卧"));
    }
    e.queryTelemetry(QStringLiteral("主卧"), 0, 10);
    {
        const auto rows = teleSpy.last().at(0).value<QVector<TelemetryRow>>();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(teleSpy.last().at(1).toInt(), 2);
        QCOMPARE(rows.last().room, QStringLiteral("主卧"));
    }

    // ---- 告警筛选与确认 ----
    e.queryAlarms(1, QString(), 0);
    QCOMPARE(alarmSpy.count(), 1);
    const auto activeRows = alarmSpy.last().at(0).value<QVector<AlarmRow>>();
    QCOMPARE(activeRows.size(), 1);
    const qint64 alarmId = activeRows.first().id;
    e.queryAlarms(4, QString(), 0);
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 0);
    e.queryAlarms(0, QStringLiteral("主卧"), 0);
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 0);
    e.queryAlarms(0, QStringLiteral("客厅"), 1); // 警告级别过滤
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 1);
    e.queryAlarms(0, QStringLiteral("客厅"), 2); // 严重级别过滤：29.8℃ 尚未达到 28+3℃
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 0);

    e.ackAlarm(alarmId);
    e.queryAlarms(3, QString(), 0); // 已确认
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 1);
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().first().status, QStringLiteral("acked"));
    e.queryAlarms(1, QString(), 0); // 活动告警（未恢复，含已确认）
    QCOMPARE(alarmSpy.last().at(0).value<QVector<AlarmRow>>().size(), 1);

    // ---- 指令查询与过滤 ----
    e.queryCommands(QString(), 0, 10);
    QCOMPARE(cmdSpy.count(), 1);
    {
        const auto rows = cmdSpy.last().at(0).value<QVector<CommandRow>>();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(cmdSpy.last().at(1).toInt(), 3);
        QCOMPARE(rows.first().room, QStringLiteral("主卧"));
        QCOMPARE(rows.last().source, QStringLiteral("manual"));
        QCOMPARE(rows.at(1).status, QStringLiteral("failed"));
    }
    e.queryCommands(QStringLiteral("客厅"), base + 1500, 10);
    {
        const auto rows = cmdSpy.last().at(0).value<QVector<CommandRow>>();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(cmdSpy.last().at(1).toInt(), 1);
        QCOMPARE(rows.first().source, QStringLiteral("auto"));
    }

    // ---- 带时间过滤的 CSV 导出 ----
    QSignalSpy exportSpy(&e, &Engine::exportFinished);
    const QString csv = dir.filePath(QStringLiteral("filtered.csv"));
    e.exportTelemetryCsv(QStringLiteral("客厅"), base + 2500, csv);
    QCOMPARE(exportSpy.last().at(1).toBool(), true);
    QCOMPARE(exportSpy.last().at(3).toInt(), 1);
    QFile f(csv);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(f.readAll());
    f.close();
    QVERIFY(text.contains(QStringLiteral("29.8")));

    e.shutdown();
}

QTEST_MAIN(TestIntegration)
#include "tst_integration.moc"
