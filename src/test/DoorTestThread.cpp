#include "DoorTestThread.h"

#include "protocol/Protocol.h"

#include <QElapsedTimer>

DoorTestThread::DoorTestThread(quint8 elevatorAddr, QChar doorType, int exclusiveId,
                               int timeoutSec, QObject *parent)
    : QThread(parent)
    , m_elevatorAddr(elevatorAddr)
    , m_doorType(doorType.toUpper())
    , m_exclusiveId(exclusiveId)
    , m_timeoutSec(timeoutSec > 0 ? timeoutSec : 30)
    , m_running(true)
    , m_waitResult(false)
{
}

void DoorTestThread::stop()
{
    m_running = false;
    m_waitMutex.lock();
    m_waitCondition.wakeAll();
    m_waitMutex.unlock();
}

void DoorTestThread::notifyDoorState(bool achieved)
{
    QMutexLocker locker(&m_waitMutex);
    m_waitResult = achieved;
    m_waitCondition.wakeAll();
}

QString DoorTestThread::waitingTarget() const
{
    QMutexLocker locker(&m_stateMutex);
    return m_waitingFor;
}

void DoorTestThread::sendDoorCommand(bool open)
{
    quint8 data2;
    if (m_doorType == QLatin1Char('B'))
        data2 = open ? 0x04 : 0x08;
    else
        data2 = open ? 0x01 : 0x02;

    const quint8 data1 = m_exclusiveId != 0
                             ? static_cast<quint8>(0x10 | (m_exclusiveId & 0x0F))
                             : 0x00;

    QByteArray frame;
    frame.append(static_cast<char>(m_elevatorAddr));
    frame.append(static_cast<char>(0x00));
    frame.append(static_cast<char>(data1));
    frame.append(static_cast<char>(data2));
    frame.append(static_cast<char>(Protocol::crc8(frame)));

    emit txFrame(frame);
}

bool DoorTestThread::waitForDoorState(const QString &target)
{
    {
        QMutexLocker locker(&m_stateMutex);
        m_waitingFor = target;
    }
    {
        QMutexLocker locker(&m_waitMutex);
        m_waitResult = false;
    }

    emit waitRequest(m_elevatorAddr, m_doorType, target == QLatin1String("open"));

    const bool open = (target == QLatin1String("open"));
    sendDoorCommand(open);

    QElapsedTimer timer;
    timer.start();

    bool result = false;
    {
        QMutexLocker locker(&m_waitMutex);
        while (m_running && timer.elapsed() < m_timeoutSec * 1000) {
            // 每秒醒来一次，未到位且未超时就重发指令
            if (m_waitCondition.wait(&m_waitMutex, 1000)) {
                result = m_waitResult;
                break;
            }
            if (!m_running)
                break;
            if (timer.elapsed() < m_timeoutSec * 1000) {
                locker.unlock();
                sendDoorCommand(open);
                locker.relock();
            }
        }
    }

    {
        QMutexLocker locker(&m_stateMutex);
        m_waitingFor.clear();
    }
    return result;
}

void DoorTestThread::run()
{
    int cycle = 0;
    while (m_running) {
        ++cycle;
        emit cycleChanged(cycle);

        // 开门
        emit statusChanged(QString::fromUtf8("第%1次循环：开始开门").arg(cycle));
        QElapsedTimer timer;
        timer.start();
        if (waitForDoorState(QString::fromUtf8("open"))) {
            emit statusChanged(QString::fromUtf8("第%1次循环：开门完成，耗时 %2 秒")
                                   .arg(cycle)
                                   .arg(timer.elapsed() / 1000.0, 0, 'f', 2));
        } else {
            emit testError(QString::fromUtf8("第%1次循环：开门超时（%2秒）")
                               .arg(cycle)
                               .arg(m_timeoutSec));
            break;
        }

        if (!m_running)
            break;
        QThread::sleep(2);

        // 关门
        emit statusChanged(QString::fromUtf8("第%1次循环：开始关门").arg(cycle));
        timer.restart();
        if (waitForDoorState(QString::fromUtf8("close"))) {
            emit statusChanged(QString::fromUtf8("第%1次循环：关门完成，耗时 %2 秒")
                                   .arg(cycle)
                                   .arg(timer.elapsed() / 1000.0, 0, 'f', 2));
        } else {
            emit testError(QString::fromUtf8("第%1次循环：关门超时（%2秒）")
                               .arg(cycle)
                               .arg(m_timeoutSec));
            break;
        }

        if (!m_running)
            break;
        QThread::sleep(2);
    }

    emit testFinished();
}
