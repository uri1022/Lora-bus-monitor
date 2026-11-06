#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSet>

#include "comm/SerialComm.h"
#include "protocol/Protocol.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTextEdit;
class DoorTestThread;

/**
 * 主窗口骨架。
 * 后续在此基础上补充：电梯/机器人数据表、日志、开门测试等模块。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void showCommSettings();
    void toggleCommunication();
    void sendCommand();
    void updateSendParamVisibility();
    void onExclusiveToggled(bool checked);
    // 开关门测试
    void startDoorTest();
    void stopDoorTest();
    void onTestStatus(const QString &message);
    void onTestCycle(int cycle);
    void onTestFinished();
    void onTestError(const QString &message);
    void onTestWaitRequest(quint8 elevatorAddr, QChar doorType, bool doorOpen);

private:
    void setupUi();
    void setupTables();
    QWidget *createDoorTestTab(QWidget *parent);
    void updateCommState();
    void handleDoorTestFrame(const Protocol::ElevatorData &data);
    void logTestMessage(const QString &message);

    // 追加一条全量收发记录
    void appendRawLog(const QString &direction, const QByteArray &data);

    // 接收缓冲与帧解析
    void handleReceivedData(const QByteArray &data);
    void appendElevatorRow(const Protocol::ElevatorData &data);
    void appendRobotRow(const Protocol::RobotData &data);
    void appendAlertRow(const QString &timestamp, const QString &addr,
                        const QString &message, const QString &rawData);
    void checkDoorAlert(const Protocol::ElevatorData &data);

    // 通信
    SerialComm *m_serial;
    SerialComm::Settings m_serialSettings;
    QByteArray m_rxBuffer;                  // 串口接收缓冲
    QSet<QString> m_doorAlertActive;        // 已告警（AB门同时开）的地址

    // 界面控件
    QTabWidget *m_tabWidget;          // 电梯 / 机器人 / 告警 / 全量日志
    QPushButton *m_commButton;        // 通信设置
    QPushButton *m_openButton;        // 打开 / 关闭串口
    QLabel *m_statusLabel;            // 底部状态栏文本
    QTableWidget *m_elevatorTable;
    QTableWidget *m_robotTable;
    QTableWidget *m_alertTable;
    QTableWidget *m_rawTable;

    // 发送指令面板
    QComboBox *m_addrCombo;
    QComboBox *m_cmdCombo;
    QSpinBox *m_floorSpin;
    QRadioButton *m_doorARadio;
    QRadioButton *m_doorBRadio;
    QCheckBox *m_exclusiveCheck;
    QComboBox *m_exclusiveCombo;
    QSpinBox *m_exclusiveAddrSpin;
    QPushButton *m_sendButton;

    // 开关门测试
    DoorTestThread *m_testThread;
    QComboBox *m_testAddrCombo;
    QRadioButton *m_testDoorARadio;
    QRadioButton *m_testDoorBRadio;
    QSpinBox *m_testExclusiveSpin;
    QSpinBox *m_testTimeoutSpin;
    QLabel *m_testElevatorLabel;
    QLabel *m_testStatusLabel;
    QLabel *m_testCycleLabel;
    QTextEdit *m_testLog;
    QPushButton *m_testStartButton;
    QPushButton *m_testStopButton;
};

#endif // MAINWINDOW_H
