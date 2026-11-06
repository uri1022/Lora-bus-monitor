#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QString>
#include <QVector>

namespace Protocol {

const quint8 VALID_ADDR_MIN = 0xA0;
const quint8 VALID_ADDR_MAX = 0xAF;

// CRC8（多项式 0x07），与 Python 版保持一致
quint8 crc8(const char *data, int length);
quint8 crc8(const QByteArray &data);

// 从接收缓冲区中切出完整帧：先尝试 5 字节机器人帧，再尝试 6 字节电梯帧
struct ParsedFrame {
    enum Type { ElevatorFrame, RobotFrame };
    Type type;
    QByteArray raw;
};
QVector<ParsedFrame> extractFrames(QByteArray &buffer);

// 电梯帧（6 字节）：addr + data0~data3 + CRC8
struct ElevatorData {
    QString timestamp;
    QString addr;          // 0xA0
    QString rawData;       // 完整帧 HEX
    QString floor;         // 楼层，0 显示为“不在平层”
    QString moving;
    QString up;
    QString down;
    QString status;
    QString exclusive;
    QString doorAStatus;
    QString doorBStatus;
    bool doorAOpen = false;
    bool doorAClose = false;
    bool doorBOpen = false;
    bool doorBClose = false;
};

// 机器人帧（5 字节）：addr + data0~data2 + CRC8
struct RobotData {
    QString timestamp;
    QString addr;
    QString rawData;
    QString selectedFloor;  // 0 显示为“无”
    QString exclusiveReq;   // 请求 / 取消 / 无效
    QString robotAddr;
    QString requestFlag;
    bool doorAOpen = false;
    bool doorAClose = false;
    bool doorBOpen = false;
    bool doorBClose = false;
};

bool parseElevatorFrame(const QByteArray &frame, ElevatorData *data);
bool parseRobotFrame(const QByteArray &frame, RobotData *data);

QString elevatorStatusText(quint8 value);
QString exclusiveText(quint8 value);
QString toHex(const QByteArray &data);

} // namespace Protocol

#endif // PROTOCOL_H
