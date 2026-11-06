#include "Protocol.h"

#include <QDateTime>
#include <QHash>

namespace Protocol {

namespace {

// 单字节转两位大写 HEX
QString hex2(quint8 value)
{
    QString text = QString::number(value, 16).toUpper();
    if (text.size() < 2)
        text.prepend(QLatin1Char('0'));
    return text;
}

QString addrText(quint8 addr)
{
    return QString::fromUtf8("0x") + hex2(addr);
}

QString unknownText(quint8 value)
{
    return QString::fromUtf8("未知(0x") + hex2(value) + QLatin1Char(')');
}

QString doorStatusText(bool openSignal, bool closeSignal)
{
    if (openSignal && closeSignal)
        return QString::fromUtf8("异常");
    if (openSignal)
        return QString::fromUtf8("开门");
    if (closeSignal)
        return QString::fromUtf8("关门");
    return QString::fromUtf8("运动中");
}

QString nowText()
{
    return QDateTime::currentDateTime().toString(QString::fromUtf8("yyyy-MM-dd HH:mm:ss.zzz"));
}

} // namespace

quint8 crc8(const char *data, int length)
{
    quint8 crc = 0x00;
    for (int i = 0; i < length; ++i) {
        crc ^= static_cast<quint8>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x80)
                crc = static_cast<quint8>((crc << 1) ^ 0x07);
            else
                crc = static_cast<quint8>(crc << 1);
        }
    }
    return crc;
}

quint8 crc8(const QByteArray &data)
{
    return crc8(data.constData(), data.size());
}

QVector<ParsedFrame> extractFrames(QByteArray &buffer)
{
    QVector<ParsedFrame> frames;
    int index = 0;

    while (index < buffer.size()) {
        const quint8 addr = static_cast<quint8>(buffer.at(index));
        if (addr < VALID_ADDR_MIN || addr > VALID_ADDR_MAX) {
            ++index;
            continue;
        }

        // 数据不足以判断整帧时保留，等待后续字节
        if (index + 5 > buffer.size())
            break;

        // 机器人帧：5 字节，CRC 校验前 4 字节
        if (crc8(buffer.constData() + index, 4) == static_cast<quint8>(buffer.at(index + 4))) {
            ParsedFrame frame;
            frame.type = ParsedFrame::RobotFrame;
            frame.raw = buffer.mid(index, 5);
            frames.append(frame);
            buffer.remove(index, 5);
            continue;
        }

        // 不足 6 字节时先等待，避免把电梯帧的帧头当垃圾丢掉
        if (index + 6 > buffer.size())
            break;

        // 电梯帧：6 字节，CRC 校验前 5 字节
        if (crc8(buffer.constData() + index, 5) == static_cast<quint8>(buffer.at(index + 5))) {
            ParsedFrame frame;
            frame.type = ParsedFrame::ElevatorFrame;
            frame.raw = buffer.mid(index, 6);
            frames.append(frame);
            buffer.remove(index, 6);
            continue;
        }

        // 校验都不通过，跳过该字节继续找帧头
        ++index;
    }

    if (index > 0)
        buffer.remove(0, index);

    // 防止异常数据让缓冲区无限增长（正常一帧不超过 6 字节）
    if (buffer.size() > 4096)
        buffer.clear();

    return frames;
}

bool parseElevatorFrame(const QByteArray &frame, ElevatorData *data)
{
    if (!data || frame.size() != 6)
        return false;

    const quint8 addr = static_cast<quint8>(frame.at(0));
    const quint8 data0 = static_cast<quint8>(frame.at(1));
    const quint8 data1 = static_cast<quint8>(frame.at(2));
    const quint8 data2 = static_cast<quint8>(frame.at(3));
    const quint8 data3 = static_cast<quint8>(frame.at(4));

    const quint8 floorRaw = data0 & 0x1F;

    data->timestamp = nowText();
    data->addr = addrText(addr);
    data->rawData = toHex(frame);
    data->floor = floorRaw == 0 ? QString::fromUtf8("不在平层") : QString::number(floorRaw);
    data->moving = (data0 & 0x80) ? QString::fromUtf8("是") : QString::fromUtf8("否");
    data->up = (data0 & 0x20) ? QString::fromUtf8("是") : QString::fromUtf8("否");
    data->down = (data0 & 0x40) ? QString::fromUtf8("是") : QString::fromUtf8("否");
    data->status = elevatorStatusText(data1);
    data->exclusive = exclusiveText(data2);

    data->doorAOpen = (data3 & 0x01) != 0;
    data->doorAClose = (data3 & 0x02) != 0;
    data->doorBOpen = (data3 & 0x04) != 0;
    data->doorBClose = (data3 & 0x08) != 0;
    data->doorAStatus = doorStatusText(data->doorAOpen, data->doorAClose);
    data->doorBStatus = doorStatusText(data->doorBOpen, data->doorBClose);
    return true;
}

bool parseRobotFrame(const QByteArray &frame, RobotData *data)
{
    if (!data || frame.size() != 5)
        return false;

    const quint8 addr = static_cast<quint8>(frame.at(0));
    const quint8 data0 = static_cast<quint8>(frame.at(1));
    const quint8 data1 = static_cast<quint8>(frame.at(2));
    const quint8 data2 = static_cast<quint8>(frame.at(3));

    const quint8 selectedFloor = data0 & 0x1F;
    const bool requestFlag = (data1 & 0x10) != 0;

    data->timestamp = nowText();
    data->addr = addrText(addr);
    data->rawData = toHex(frame);
    data->selectedFloor = selectedFloor == 0 ? QString::fromUtf8("无")
                                             : QString::number(selectedFloor);
    data->exclusiveReq = data1 == 0x00 ? QString::fromUtf8("无效")
                                       : (requestFlag ? QString::fromUtf8("请求")
                                                      : QString::fromUtf8("取消"));
    data->robotAddr = data1 == 0x00 ? QString::fromUtf8("-")
                                    : QString::number(data1 & 0x0F);
    data->requestFlag = data1 == 0x00 ? QString::fromUtf8("-")
                                      : (requestFlag ? QString::fromUtf8("请求")
                                                     : QString::fromUtf8("取消"));

    data->doorAOpen = (data2 & 0x01) != 0;
    data->doorAClose = (data2 & 0x02) != 0;
    data->doorBOpen = (data2 & 0x04) != 0;
    data->doorBClose = (data2 & 0x08) != 0;
    return true;
}

QString elevatorStatusText(quint8 value)
{
    static const QHash<quint8, QString> map = {
        {0x00, QString::fromUtf8("正常")},
        {0x01, QString::fromUtf8("检修")},
        {0x02, QString::fromUtf8("相序故障")},
        {0x03, QString::fromUtf8("接地故障")},
        {0x04, QString::fromUtf8("运行次数")},
        {0x05, QString::fromUtf8("急停故障")},
        {0x06, QString::fromUtf8("门锁故障")},
        {0x07, QString::fromUtf8("上限位故障")},
        {0x08, QString::fromUtf8("下限位故障")},
        {0x09, QString::fromUtf8("接触器粘连故障")},
        {0x0a, QString::fromUtf8("继电器粘连故障")},
        {0x0b, QString::fromUtf8("出站超时故障")},
        {0x0c, QString::fromUtf8("运行超时故障")},
        {0x0d, QString::fromUtf8("多站输入故障")},
        {0x0e, QString::fromUtf8("锁梯状态")},
        {0x0f, QString::fromUtf8("变频器故障")},
        {0xff, QString::fromUtf8("未知(0xFF)")},
    };
    return map.value(value, unknownText(value));
}

QString exclusiveText(quint8 value)
{
    static const QHash<quint8, QString> map = {
        {0x00, QString::fromUtf8("无")},
        {0x01, QString::fromUtf8("机器人1")},
        {0x02, QString::fromUtf8("机器人2")},
        {0x03, QString::fromUtf8("机器人3")},
        {0x04, QString::fromUtf8("机器人4")},
        {0x05, QString::fromUtf8("机器人5")},
        {0x06, QString::fromUtf8("机器人6")},
        {0x07, QString::fromUtf8("机器人7")},
        {0x08, QString::fromUtf8("机器人8")},
        {0x09, QString::fromUtf8("机器人9")},
        {0x0a, QString::fromUtf8("机器人10")},
        {0x0b, QString::fromUtf8("机器人11")},
        {0x0c, QString::fromUtf8("机器人12")},
        {0x0d, QString::fromUtf8("机器人13")},
        {0x0e, QString::fromUtf8("机器人14")},
        {0x0f, QString::fromUtf8("机器人15")},
        {0xfe, QString::fromUtf8("独占异常")},
    };
    return map.value(value, unknownText(value));
}

QString toHex(const QByteArray &data)
{
    QString text;
    text.reserve(data.size() * 3);
    for (int i = 0; i < data.size(); ++i) {
        if (i > 0)
            text += QLatin1Char(' ');
        text += hex2(static_cast<quint8>(data.at(i)));
    }
    return text;
}

} // namespace Protocol
