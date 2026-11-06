#ifndef DOORTESTTHREAD_H
#define DOORTESTTHREAD_H

#include <QMutex>
#include <QString>
#include <QThread>
#include <QWaitCondition>
#include <atomic>

/**
 * 自动开关门测试线程。
 * 循环执行“开门 → 等待到位 → 关门 → 等待到位”，超时未到位会重发指令；
 * 发送指令通过 txFrame 信号交给主线程执行，避免跨线程操作串口。
 */
class DoorTestThread : public QThread
{
    Q_OBJECT

public:
    DoorTestThread(quint8 elevatorAddr, QChar doorType, int exclusiveId,
                   int timeoutSec, QObject *parent = nullptr);

    void stop();
    // 主线程收到匹配的到位帧后调用
    void notifyDoorState(bool achieved);

    quint8 elevatorAddr() const { return m_elevatorAddr; }
    QChar doorType() const { return m_doorType; }

    // 当前等待目标："open" / "close"，无等待时为空
    QString waitingTarget() const;

signals:
    void statusChanged(const QString &message);
    void cycleChanged(int cycle);
    void testFinished();
    void testError(const QString &message);
    void waitRequest(quint8 elevatorAddr, QChar doorType, bool doorOpen);
    void txFrame(const QByteArray &frame);

protected:
    void run() override;

private:
    void sendDoorCommand(bool open);
    bool waitForDoorState(const QString &target);

    const quint8 m_elevatorAddr;
    const QChar m_doorType;
    const int m_exclusiveId;
    const int m_timeoutSec;

    std::atomic_bool m_running;
    mutable QMutex m_stateMutex;      // 保护 m_waitingFor
    QString m_waitingFor;

    QMutex m_waitMutex;
    QWaitCondition m_waitCondition;
    bool m_waitResult;
};

#endif // DOORTESTTHREAD_H
