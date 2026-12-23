#include "ui/mainwindow.h"
#include "ui/theme.h"

#include "core/types.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>

namespace {

QMutex g_logMutex;
QFile *g_logFile = nullptr;

void fileMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    Q_UNUSED(context);
    const char *level = "INFO";
    switch (type) {
    case QtDebugMsg:
        level = "DEBUG";
        break;
    case QtInfoMsg:
        level = "INFO";
        break;
    case QtWarningMsg:
        level = "WARN";
        break;
    case QtCriticalMsg:
        level = "ERROR";
        break;
    case QtFatalMsg:
        level = "FATAL";
        break;
    }
    const QString line = QStringLiteral("[%1] [%2] %3\n")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                                  QString::fromLatin1(level), msg);
    {
        QMutexLocker locker(&g_logMutex);
        if (g_logFile && g_logFile->isOpen()) {
            g_logFile->write(line.toUtf8());
            g_logFile->flush();
        }
    }
    if (type == QtFatalMsg)
        abort();
}

void registerMetaTypes()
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

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("EnvGuard"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("DGUT"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("EnvGuard 室内环境检测与智能调节系统"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption portOpt(QStringLiteral("port"), QStringLiteral("TCP 监听端口（默认 9527）"), QStringLiteral("port"),
                               QStringLiteral("9527"));
    QCommandLineOption dbOpt(QStringLiteral("db"), QStringLiteral("SQLite 数据库路径（默认 <程序目录>/data/envmon.db）"),
                             QStringLiteral("path"));
    QCommandLineOption logOpt(QStringLiteral("log"), QStringLiteral("运行日志路径（默认 <程序目录>/logs/envmon.log）"),
                              QStringLiteral("path"));
    parser.addOption(portOpt);
    parser.addOption(dbOpt);
    parser.addOption(logOpt);
    parser.process(app);

    bool okPort = false;
    const int port = parser.value(portOpt).toInt(&okPort);
    if (!okPort || port <= 0 || port > 65535) {
        qCritical("端口参数无效：%s", qPrintable(parser.value(portOpt)));
        return 2;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    QString dbPath = parser.value(dbOpt);
    if (dbPath.isEmpty())
        dbPath = appDir + QStringLiteral("/data/envmon.db");
    QString logPath = parser.value(logOpt);
    if (logPath.isEmpty())
        logPath = appDir + QStringLiteral("/logs/envmon.log");

    QDir().mkpath(QFileInfo(logPath).absolutePath());
    // 日志超过 5MB 时轮转一次
    if (QFileInfo(logPath).size() > 5 * 1024 * 1024) {
        const QString old = logPath + QStringLiteral(".old");
        QFile::remove(old);
        QFile::rename(logPath, old);
    }
    g_logFile = new QFile(logPath);
    if (g_logFile->open(QIODevice::WriteOnly | QIODevice::Append)) {
        qInstallMessageHandler(fileMessageHandler);
    }

    registerMetaTypes();
    Theme::apply(app);

    qInfo().noquote() << QStringLiteral("EnvGuard v1.0.0 启动 | 端口 %1 | 数据库 %2")
                             .arg(port)
                             .arg(QDir::toNativeSeparators(dbPath));

    MainWindow window(dbPath, quint16(port));
    window.show();
    const int rc = app.exec();

    qInfo().noquote() << QStringLiteral("EnvGuard 退出，返回码 %1").arg(rc);
    delete g_logFile;
    g_logFile = nullptr;
    return rc;
}
