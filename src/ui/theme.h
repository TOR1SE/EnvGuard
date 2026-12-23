#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;
class QWidget;

namespace Theme {

// 统一配色（浅色主题）
inline const QColor Bg = QColor(0xF4, 0xF6, 0xFB);
inline const QColor Card = QColor(0xFF, 0xFF, 0xFF);
inline const QColor CardAlt = QColor(0xF8, 0xFA, 0xFD);
inline const QColor Border = QColor(0xE6, 0xEA, 0xF3);
inline const QColor Grid = QColor(0xED, 0xF1, 0xF7);
inline const QColor Text = QColor(0x0F, 0x17, 0x2A);
inline const QColor SubText = QColor(0x64, 0x74, 0x8B);
inline const QColor Muted = QColor(0x94, 0xA3, 0xB8);
inline const QColor Accent = QColor(0x25, 0x63, 0xEB);
inline const QColor AccentSoft = QColor(0xEA, 0xF2, 0xFF);
inline const QColor Success = QColor(0x10, 0xB9, 0x81);
inline const QColor SuccessDark = QColor(0x04, 0x78, 0x57);
inline const QColor Warning = QColor(0xF5, 0x9E, 0x0B);
inline const QColor WarningDark = QColor(0xB4, 0x53, 0x09);
inline const QColor Danger = QColor(0xEF, 0x44, 0x44);
inline const QColor DangerDark = QColor(0xB9, 0x1C, 0x1C);
inline const QColor Purple = QColor(0x7C, 0x3A, 0xED);
inline const QColor Teal = QColor(0x0D, 0x94, 0x88);
inline const QColor Orange = QColor(0xF9, 0x73, 0x16);

QColor roomColor(const QString &room);
QColor metricColor(const QString &metric);
QString metricUnit(const QString &metric);
int metricDecimals(const QString &metric);
QString metricTitle(const QString &metric);
QString commandName(const QString &cmd);
QString commandParamsText(const QString &cmd, const QString &paramsJson);
QString statusName(const QString &status);
QString sourceName(const QString &source);

QIcon appIcon(int size = 64);
void apply(QApplication &app);
QString formatTime(qint64 ms, const QString &format = QStringLiteral("HH:mm:ss"));
void repolish(QWidget *w);

} // namespace Theme
