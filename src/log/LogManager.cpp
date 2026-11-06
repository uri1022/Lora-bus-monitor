#include "LogManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTextStream>

namespace {

QString quoteCsv(const QString &value)
{
    if (value.contains(QLatin1Char(',')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n'))) {
        QString escaped = value;
        escaped.replace(QLatin1Char('"'), QString::fromUtf8("\"\""));
        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }
    return value;
}

} // namespace

LogManager &LogManager::instance()
{
    static LogManager manager;
    return manager;
}

LogManager::LogManager() = default;

void LogManager::rotateIfNeeded()
{
    const QString today = QDate::currentDate().toString(QString::fromUtf8("yyyyMMdd"));
    if (m_date == today)
        return;

    m_date = today;
    m_elevatorPath = logPath(QString::fromUtf8("elevator_log"), today);
    m_robotPath = logPath(QString::fromUtf8("robot_log"), today);
    m_alertPath = logPath(QString::fromUtf8("alert_log"), today);
    m_rawPath = logPath(QString::fromUtf8("LoraLog"), today);

    ensureFile(m_elevatorPath, {QString::fromUtf8("Timestamp"), QString::fromUtf8("Address"),
                                QString::fromUtf8("RawData"), QString::fromUtf8("Floor"),
                                QString::fromUtf8("Moving"), QString::fromUtf8("Up"),
                                QString::fromUtf8("Down"), QString::fromUtf8("Status"),
                                QString::fromUtf8("ExclusiveRobot"),
                                QString::fromUtf8("DoorA_Status"), QString::fromUtf8("DoorB_Status")});

    ensureFile(m_robotPath, {QString::fromUtf8("Timestamp"), QString::fromUtf8("Address"),
                             QString::fromUtf8("RawData"), QString::fromUtf8("SelectedFloor"),
                             QString::fromUtf8("ExclusiveRequest"), QString::fromUtf8("RobotAddr"),
                             QString::fromUtf8("RequestFlag"), QString::fromUtf8("DoorA_Open"),
                             QString::fromUtf8("DoorA_Close"), QString::fromUtf8("DoorB_Open"),
                             QString::fromUtf8("DoorB_Close")});

    ensureFile(m_alertPath, {QString::fromUtf8("Timestamp"), QString::fromUtf8("Address"),
                             QString::fromUtf8("Message"), QString::fromUtf8("RawData")});

    ensureFile(m_rawPath, {QString::fromUtf8("Timestamp"), QString::fromUtf8("Direction"),
                           QString::fromUtf8("RawData")});
}

QString LogManager::logPath(const QString &baseName, const QString &date) const
{
    const QString dir = QCoreApplication::applicationDirPath() + QString::fromUtf8("/LoraLog");
    QDir().mkpath(dir);
    return QString::fromUtf8("%1/%2_%3.csv").arg(dir, baseName, date);
}

void LogManager::ensureFile(const QString &path, const QStringList &headers)
{
    if (QFileInfo::exists(path))
        return;
    appendLine(path, headers);
}

void LogManager::appendLine(const QString &path, const QStringList &values)
{
    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::WriteOnly | QIODevice::Text))
        return;

    QStringList cells;
    cells.reserve(values.size());
    for (const QString &value : values)
        cells << quoteCsv(value);

    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    stream << cells.join(QLatin1Char(',')) << QLatin1Char('\n');
}

void LogManager::logRaw(const QString &direction, const QByteArray &data)
{
    rotateIfNeeded();
    appendLine(m_rawPath,
               {QDateTime::currentDateTime().toString(QString::fromUtf8("yyyy-MM-dd HH:mm:ss.zzz")),
                direction, Protocol::toHex(data)});
}

void LogManager::logElevator(const Protocol::ElevatorData &data)
{
    rotateIfNeeded();
    appendLine(m_elevatorPath,
               {data.timestamp, data.addr, data.rawData, data.floor, data.moving,
                data.up, data.down, data.status, data.exclusive,
                data.doorAStatus, data.doorBStatus});
}

void LogManager::logRobot(const Protocol::RobotData &data)
{
    rotateIfNeeded();
    appendLine(m_robotPath,
               {data.timestamp, data.addr, data.rawData, data.selectedFloor,
                data.exclusiveReq, data.robotAddr, data.requestFlag,
                data.doorAOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                data.doorAClose ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                data.doorBOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                data.doorBClose ? QString::fromUtf8("是") : QString::fromUtf8("否")});
}

void LogManager::logAlert(const QString &timestamp, const QString &addr,
                          const QString &message, const QString &rawData)
{
    rotateIfNeeded();
    appendLine(m_alertPath, {timestamp, addr, message, rawData});
}
