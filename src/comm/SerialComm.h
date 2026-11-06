#ifndef SERIALCOMM_H
#define SERIALCOMM_H

#include <QObject>
#include <QSerialPort>
#include <QStringList>

/**
 * 串口通信封装。
 * 负责串口参数初始化、打开、关闭与收发，数据通过信号抛出，不直接操作界面。
 */
class SerialComm : public QObject
{
    Q_OBJECT

public:
    struct Settings {
        QString portName;                                  // 如 "COM3"
        qint32 baudRate = 115200;                          // 波特率
        QSerialPort::DataBits dataBits = QSerialPort::Data8;
        QSerialPort::Parity parity = QSerialPort::NoParity;
        QSerialPort::StopBits stopBits = QSerialPort::OneStop;
        QSerialPort::FlowControl flowControl = QSerialPort::NoFlowControl;
    };

    explicit SerialComm(QObject *parent = nullptr);
    ~SerialComm() override;

    // 枚举可用串口名，如 "COM3"
    static QStringList availablePorts();
    // 获取串口描述，用于界面显示，如 "USB-SERIAL CH340"
    static QString portDescription(const QString &portName);

    // 初始化参数并打开串口；已打开时会先关闭再重新打开
    bool open(const Settings &settings);
    // 关闭串口（可重复调用）
    void close();

    bool isOpen() const;
    QString portName() const;
    QString lastError() const;

    // 发送数据，返回是否全部写入
    bool sendData(const QByteArray &data);

signals:
    void dataReceived(const QByteArray &data);
    void errorOccurred(const QString &message);
    void statusChanged(const QString &status);

private slots:
    void onReadyRead();
    void onSerialError(QSerialPort::SerialPortError error);

private:
    void applySettings(const Settings &settings);
    void reportError(const QString &message);

    QSerialPort *m_port;
    QString m_lastError;
};

#endif // SERIALCOMM_H
