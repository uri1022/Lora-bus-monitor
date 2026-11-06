#ifndef LOGMANAGER_H
#define LOGMANAGER_H

#include <QString>
#include <QStringList>

#include "protocol/Protocol.h"

/**
 * CSV 日志管理：按日期分文件，写入电梯 / 机器人 / 告警 / 全量收发四类日志。
 * 日志目录为可执行文件所在目录下的 LoraLog。
 */
class LogManager
{
public:
    static LogManager &instance();

    void logRaw(const QString &direction, const QByteArray &data);
    void logElevator(const Protocol::ElevatorData &data);
    void logRobot(const Protocol::RobotData &data);
    void logAlert(const QString &timestamp, const QString &addr,
                  const QString &message, const QString &rawData);

private:
    LogManager();
    void rotateIfNeeded();
    void ensureFile(const QString &path, const QStringList &headers);
    void appendLine(const QString &path, const QStringList &values);
    QString logPath(const QString &baseName, const QString &date) const;

    QString m_date;
    QString m_elevatorPath;
    QString m_robotPath;
    QString m_alertPath;
    QString m_rawPath;
};

#endif // LOGMANAGER_H
