#include "SerialComm.h"

#include <QSerialPortInfo>

SerialComm::SerialComm(QObject *parent)
    : QObject(parent)
    , m_port(new QSerialPort(this))
{
    // 初始化：绑定数据到达与错误信号
    connect(m_port, &QSerialPort::readyRead, this, &SerialComm::onReadyRead);
    connect(m_port, &QSerialPort::errorOccurred, this, &SerialComm::onSerialError);
}

SerialComm::~SerialComm()
{
    close();
}

QStringList SerialComm::availablePorts()
{
    QStringList result;
    const auto infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos)
        result << info.portName();
    return result;
}

QString SerialComm::portDescription(const QString &portName)
{
    const auto infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos) {
        if (info.portName() == portName)
            return info.description();
    }
    return QString();
}

bool SerialComm::open(const Settings &settings)
{
    // 已打开则先关闭，保证参数按本次设置重新初始化
    if (m_port->isOpen())
        close();

    if (settings.portName.isEmpty()) {
        reportError(QString::fromUtf8("未选择串口"));
        return false;
    }

    m_port->setPortName(settings.portName);
    applySettings(settings);

    if (!m_port->open(QIODevice::ReadWrite)) {
        reportError(QString::fromUtf8("打开串口 %1 失败：%2")
                        .arg(settings.portName, m_port->errorString()));
        return false;
    }

    m_port->clear(QSerialPort::AllDirections);
    emit statusChanged(QString::fromUtf8("串口已打开：%1 @ %2")
                           .arg(settings.portName)
                           .arg(settings.baudRate));
    return true;
}

void SerialComm::close()
{
    if (!m_port->isOpen())
        return;

    const QString name = m_port->portName();
    m_port->close();
    emit statusChanged(QString::fromUtf8("串口已关闭：%1").arg(name));
}

bool SerialComm::isOpen() const
{
    return m_port->isOpen();
}

QString SerialComm::portName() const
{
    return m_port->portName();
}

QString SerialComm::lastError() const
{
    return m_lastError;
}

bool SerialComm::sendData(const QByteArray &data)
{
    if (!m_port->isOpen()) {
        reportError(QString::fromUtf8("串口未打开，无法发送数据"));
        return false;
    }

    const qint64 written = m_port->write(data);
    if (written != data.size()) {
        reportError(QString::fromUtf8("串口发送失败：%1").arg(m_port->errorString()));
        return false;
    }
    return true;
}

void SerialComm::applySettings(const Settings &settings)
{
    m_port->setBaudRate(settings.baudRate);
    m_port->setDataBits(settings.dataBits);
    m_port->setParity(settings.parity);
    m_port->setStopBits(settings.stopBits);
    m_port->setFlowControl(settings.flowControl);
    m_port->setReadBufferSize(0);    // 不限制读缓冲
}

void SerialComm::onReadyRead()
{
    const QByteArray data = m_port->readAll();
    if (!data.isEmpty())
        emit dataReceived(data);
}

void SerialComm::onSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError)
        return;

    reportError(QString::fromUtf8("串口异常：%1").arg(m_port->errorString()));

    // 设备被拔出等资源类错误：主动关闭，等待上层重连
    if (error == QSerialPort::ResourceError || error == QSerialPort::DeviceNotFoundError)
        close();
}

void SerialComm::reportError(const QString &message)
{
    m_lastError = message;
    emit errorOccurred(message);
}
