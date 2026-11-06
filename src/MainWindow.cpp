#include "MainWindow.h"

#include "CommSettingsDialog.h"
#include "log/LogManager.h"
#include "test/DoorTestThread.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidget>

namespace {
// 单表最多保留的行数，避免长时间运行占用过多内存
const int kMaxRawRows = 5000;
const int kMaxDataRows = 5000;

QTableWidget *createTable(QWidget *parent, const QStringList &headers)
{
    auto *table = new QTableWidget(parent);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    return table;
}

void appendRow(QTableWidget *table, const QStringList &values, int maxRows)
{
    if (table->rowCount() >= maxRows)
        table->removeRow(0);

    const int row = table->rowCount();
    table->insertRow(row);
    for (int column = 0; column < values.size(); ++column)
        table->setItem(row, column, new QTableWidgetItem(values.at(column)));

    table->scrollToBottom();
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_serial(new SerialComm(this))
    , m_tabWidget(nullptr)
    , m_commButton(nullptr)
    , m_openButton(nullptr)
    , m_statusLabel(nullptr)
    , m_elevatorTable(nullptr)
    , m_robotTable(nullptr)
    , m_alertTable(nullptr)
    , m_rawTable(nullptr)
    , m_addrCombo(nullptr)
    , m_cmdCombo(nullptr)
    , m_floorSpin(nullptr)
    , m_doorARadio(nullptr)
    , m_doorBRadio(nullptr)
    , m_exclusiveCheck(nullptr)
    , m_exclusiveCombo(nullptr)
    , m_exclusiveAddrSpin(nullptr)
    , m_sendButton(nullptr)
    , m_testThread(nullptr)
    , m_testAddrCombo(nullptr)
    , m_testDoorARadio(nullptr)
    , m_testDoorBRadio(nullptr)
    , m_testExclusiveSpin(nullptr)
    , m_testTimeoutSpin(nullptr)
    , m_testElevatorLabel(nullptr)
    , m_testStatusLabel(nullptr)
    , m_testCycleLabel(nullptr)
    , m_testLog(nullptr)
    , m_testStartButton(nullptr)
    , m_testStopButton(nullptr)
{
    setupUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::setupUi()
{
    setWindowTitle(QString::fromUtf8("Lora 总线监听系统（C++/Qt）"));
    resize(1200, 800);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    // 顶部：通信设置 + 打开/关闭
    auto *toolLayout = new QHBoxLayout();
    m_commButton = new QPushButton(QString::fromUtf8("通信设置"), central);
    m_openButton = new QPushButton(QString::fromUtf8("打开串口"), central);
    toolLayout->addWidget(m_commButton);
    toolLayout->addWidget(m_openButton);
    toolLayout->addStretch(1);
    layout->addLayout(toolLayout);

    // 发送指令面板
    auto *sendGroup = new QGroupBox(QString::fromUtf8("发送指令"), central);
    auto *grid = new QGridLayout(sendGroup);

    m_addrCombo = new QComboBox(sendGroup);
    m_addrCombo->setEditable(true);
    for (int addr = Protocol::VALID_ADDR_MIN; addr <= Protocol::VALID_ADDR_MAX; ++addr)
        m_addrCombo->addItem(QString::fromUtf8("0x%1").arg(QString::number(addr, 16).toUpper()));
    grid->addWidget(new QLabel(QString::fromUtf8("地址："), sendGroup), 0, 0);
    grid->addWidget(m_addrCombo, 0, 1);

    m_cmdCombo = new QComboBox(sendGroup);
    m_cmdCombo->addItems({QString::fromUtf8("选层"), QString::fromUtf8("开门"),
                          QString::fromUtf8("关门")});
    grid->addWidget(new QLabel(QString::fromUtf8("指令："), sendGroup), 0, 2);
    grid->addWidget(m_cmdCombo, 0, 3);

    // 参数：楼层 / 门选择
    auto *paramLayout = new QHBoxLayout();
    m_floorSpin = new QSpinBox(sendGroup);
    m_floorSpin->setRange(0, 31);
    m_floorSpin->setValue(1);
    m_floorSpin->setPrefix(QString::fromUtf8("楼层 "));
    m_doorARadio = new QRadioButton(QString::fromUtf8("A门"), sendGroup);
    m_doorBRadio = new QRadioButton(QString::fromUtf8("B门"), sendGroup);
    m_doorARadio->setChecked(true);
    auto *doorGroup = new QButtonGroup(sendGroup);
    doorGroup->addButton(m_doorARadio);
    doorGroup->addButton(m_doorBRadio);
    paramLayout->addWidget(m_floorSpin);
    paramLayout->addWidget(m_doorARadio);
    paramLayout->addWidget(m_doorBRadio);
    paramLayout->addStretch(1);
    grid->addLayout(paramLayout, 1, 0, 1, 4);

    // 独占
    m_exclusiveCheck = new QCheckBox(QString::fromUtf8("启用独占"), sendGroup);
    m_exclusiveCombo = new QComboBox(sendGroup);
    m_exclusiveCombo->addItems({QString::fromUtf8("请求"), QString::fromUtf8("取消")});
    m_exclusiveAddrSpin = new QSpinBox(sendGroup);
    m_exclusiveAddrSpin->setRange(1, 15);
    m_exclusiveAddrSpin->setValue(1);
    m_exclusiveCombo->setEnabled(false);
    m_exclusiveAddrSpin->setEnabled(false);
    grid->addWidget(m_exclusiveCheck, 2, 0);
    grid->addWidget(m_exclusiveCombo, 2, 1);
    grid->addWidget(m_exclusiveAddrSpin, 2, 2);

    m_sendButton = new QPushButton(QString::fromUtf8("发送指令"), sendGroup);
    m_sendButton->setMinimumHeight(32);
    grid->addWidget(m_sendButton, 3, 0, 1, 4);

    layout->addWidget(sendGroup);

    setupTables();

    m_tabWidget = new QTabWidget(central);
    m_tabWidget->addTab(m_elevatorTable, QString::fromUtf8("电梯数据"));
    m_tabWidget->addTab(m_robotTable, QString::fromUtf8("机器人数据"));
    m_tabWidget->addTab(m_alertTable, QString::fromUtf8("告警"));
    m_tabWidget->addTab(m_rawTable, QString::fromUtf8("全量日志"));
    m_tabWidget->addTab(createDoorTestTab(m_tabWidget), QString::fromUtf8("开关门测试"));
    layout->addWidget(m_tabWidget);

    setCentralWidget(central);

    m_statusLabel = new QLabel(QString::fromUtf8("未连接"), this);
    statusBar()->addWidget(m_statusLabel);

    connect(m_commButton, &QPushButton::clicked, this, &MainWindow::showCommSettings);
    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::toggleCommunication);
    connect(m_serial, &SerialComm::statusChanged, m_statusLabel, &QLabel::setText);
    connect(m_serial, &SerialComm::errorOccurred, this, [this](const QString &message) {
        m_statusLabel->setText(message);
    });
    connect(m_serial, &SerialComm::dataReceived, this, &MainWindow::handleReceivedData);
    connect(m_sendButton, &QPushButton::clicked, this, &MainWindow::sendCommand);
    connect(m_cmdCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::updateSendParamVisibility);
    connect(m_exclusiveCheck, &QCheckBox::toggled,
            this, &MainWindow::onExclusiveToggled);

    updateCommState();
    updateSendParamVisibility();
}

void MainWindow::setupTables()
{
    m_elevatorTable = createTable(this, {QString::fromUtf8("时间"), QString::fromUtf8("地址"),
                                         QString::fromUtf8("楼层"), QString::fromUtf8("运行"),
                                         QString::fromUtf8("上行"), QString::fromUtf8("下行"),
                                         QString::fromUtf8("状态"), QString::fromUtf8("独占机器人"),
                                         QString::fromUtf8("门A"), QString::fromUtf8("门B"),
                                         QString::fromUtf8("原始数据")});

    m_robotTable = createTable(this, {QString::fromUtf8("时间"), QString::fromUtf8("地址"),
                                      QString::fromUtf8("目标楼层"), QString::fromUtf8("独占请求"),
                                      QString::fromUtf8("机器人地址"), QString::fromUtf8("请求标志"),
                                      QString::fromUtf8("门A开"), QString::fromUtf8("门A关"),
                                      QString::fromUtf8("门B开"), QString::fromUtf8("门B关"),
                                      QString::fromUtf8("原始数据")});

    m_alertTable = createTable(this, {QString::fromUtf8("时间"), QString::fromUtf8("地址"),
                                      QString::fromUtf8("告警内容"), QString::fromUtf8("原始数据")});

    m_rawTable = createTable(this, {QString::fromUtf8("时间"), QString::fromUtf8("方向"),
                                    QString::fromUtf8("字节数"), QString::fromUtf8("原始数据")});
}

QWidget *MainWindow::createDoorTestTab(QWidget *parent)
{
    auto *tab = new QWidget(parent);
    auto *layout = new QVBoxLayout(tab);

    // 测试参数
    auto *paramsGroup = new QGroupBox(QString::fromUtf8("测试参数"), tab);
    auto *grid = new QGridLayout(paramsGroup);

    m_testAddrCombo = new QComboBox(paramsGroup);
    m_testAddrCombo->setEditable(true);
    for (int addr = Protocol::VALID_ADDR_MIN; addr <= Protocol::VALID_ADDR_MAX; ++addr)
        m_testAddrCombo->addItem(QString::fromUtf8("0x%1").arg(QString::number(addr, 16).toUpper()));
    grid->addWidget(new QLabel(QString::fromUtf8("电梯地址："), paramsGroup), 0, 0);
    grid->addWidget(m_testAddrCombo, 0, 1);

    grid->addWidget(new QLabel(QString::fromUtf8("门机选择："), paramsGroup), 1, 0);
    m_testDoorARadio = new QRadioButton(QString::fromUtf8("A门"), paramsGroup);
    m_testDoorBRadio = new QRadioButton(QString::fromUtf8("B门"), paramsGroup);
    m_testDoorARadio->setChecked(true);
    auto *doorGroup = new QButtonGroup(paramsGroup);
    doorGroup->addButton(m_testDoorARadio);
    doorGroup->addButton(m_testDoorBRadio);
    auto *doorLayout = new QHBoxLayout();
    doorLayout->addWidget(m_testDoorARadio);
    doorLayout->addWidget(m_testDoorBRadio);
    doorLayout->addStretch(1);
    grid->addLayout(doorLayout, 1, 1);

    grid->addWidget(new QLabel(QString::fromUtf8("独占ID (1-15, 0=不使用)："), paramsGroup), 2, 0);
    m_testExclusiveSpin = new QSpinBox(paramsGroup);
    m_testExclusiveSpin->setRange(0, 15);
    m_testExclusiveSpin->setValue(0);
    grid->addWidget(m_testExclusiveSpin, 2, 1);

    grid->addWidget(new QLabel(QString::fromUtf8("动作超时(秒)："), paramsGroup), 3, 0);
    m_testTimeoutSpin = new QSpinBox(paramsGroup);
    m_testTimeoutSpin->setRange(1, 120);
    m_testTimeoutSpin->setValue(30);
    grid->addWidget(m_testTimeoutSpin, 3, 1);

    layout->addWidget(paramsGroup);

    // 实时状态
    auto *statusGroup = new QGroupBox(QString::fromUtf8("测试中实时状态"), tab);
    auto *statusLayout = new QVBoxLayout(statusGroup);
    m_testElevatorLabel = new QLabel(QString::fromUtf8("等待测试开始"), statusGroup);
    statusLayout->addWidget(m_testElevatorLabel);
    layout->addWidget(statusGroup);

    // 测试控制
    auto *ctrlGroup = new QGroupBox(QString::fromUtf8("测试控制"), tab);
    auto *ctrlLayout = new QVBoxLayout(ctrlGroup);
    auto *buttonLayout = new QHBoxLayout();
    m_testStartButton = new QPushButton(QString::fromUtf8("开始测试"), ctrlGroup);
    m_testStopButton = new QPushButton(QString::fromUtf8("停止测试"), ctrlGroup);
    m_testStopButton->setEnabled(false);
    buttonLayout->addWidget(m_testStartButton);
    buttonLayout->addWidget(m_testStopButton);
    ctrlLayout->addLayout(buttonLayout);
    m_testStatusLabel = new QLabel(QString::fromUtf8("状态: 未开始"), ctrlGroup);
    m_testCycleLabel = new QLabel(QString::fromUtf8("循环次数: 0"), ctrlGroup);
    ctrlLayout->addWidget(m_testStatusLabel);
    ctrlLayout->addWidget(m_testCycleLabel);
    layout->addWidget(ctrlGroup);

    layout->addWidget(new QLabel(QString::fromUtf8("测试日志："), tab));
    m_testLog = new QTextEdit(tab);
    m_testLog->setReadOnly(true);
    m_testLog->setMaximumHeight(200);
    layout->addWidget(m_testLog);

    connect(m_testStartButton, &QPushButton::clicked, this, &MainWindow::startDoorTest);
    connect(m_testStopButton, &QPushButton::clicked, this, &MainWindow::stopDoorTest);

    return tab;
}

void MainWindow::showCommSettings()
{
    CommSettingsDialog dialog(this);
    dialog.setSettings(m_serialSettings);

    if (dialog.exec() != QDialog::Accepted)
        return;

    m_serialSettings = dialog.settings();
    if (m_serialSettings.portName.isEmpty()) {
        m_statusLabel->setText(QString::fromUtf8("未选择串口"));
        return;
    }

    m_statusLabel->setText(QString::fromUtf8("通信参数已保存：%1 @ %2")
                               .arg(m_serialSettings.portName)
                               .arg(m_serialSettings.baudRate));
}

void MainWindow::toggleCommunication()
{
    if (m_serial->isOpen()) {
        m_serial->close();
        updateCommState();
        return;
    }

    // 尚未配置串口时先弹出设置对话框
    if (m_serialSettings.portName.isEmpty()) {
        showCommSettings();
        if (m_serialSettings.portName.isEmpty())
            return;
    }

    if (!m_serial->open(m_serialSettings))
        QMessageBox::warning(this, QString::fromUtf8("串口打开失败"), m_serial->lastError());

    updateCommState();
}

void MainWindow::updateCommState()
{
    const bool open = m_serial->isOpen();
    m_openButton->setText(open ? QString::fromUtf8("关闭串口")
                               : QString::fromUtf8("打开串口"));
    m_sendButton->setEnabled(open);
}

void MainWindow::updateSendParamVisibility()
{
    const QString cmd = m_cmdCombo->currentText();
    const bool isFloor = (cmd == QString::fromUtf8("选层"));
    const bool isDoor = (cmd == QString::fromUtf8("开门") || cmd == QString::fromUtf8("关门"));

    m_floorSpin->setVisible(isFloor);
    m_doorARadio->setVisible(isDoor);
    m_doorBRadio->setVisible(isDoor);
}

void MainWindow::onExclusiveToggled(bool checked)
{
    m_exclusiveCombo->setEnabled(checked);
    m_exclusiveAddrSpin->setEnabled(checked);
}

void MainWindow::sendCommand()
{
    if (!m_serial->isOpen()) {
        QMessageBox::warning(this, QString::fromUtf8("警告"),
                             QString::fromUtf8("请先打开串口"));
        return;
    }

    // 解析地址：支持 0xA0 或 160 两种写法
    const QString addrText = m_addrCombo->currentText().trimmed();
    bool ok = false;
    int addr = 0;
    if (addrText.startsWith(QString::fromUtf8("0x"), Qt::CaseInsensitive))
        addr = addrText.mid(2).toInt(&ok, 16);
    else
        addr = addrText.toInt(&ok, 10);

    if (!ok || addr < Protocol::VALID_ADDR_MIN || addr > Protocol::VALID_ADDR_MAX) {
        QMessageBox::warning(this, QString::fromUtf8("错误"),
                             QString::fromUtf8("地址格式错误，应为 0xA0~0xAF 之间的十六进制数"));
        return;
    }

    const QString cmd = m_cmdCombo->currentText();
    quint8 data0 = 0x00;
    quint8 data1 = 0x00;
    quint8 data2 = 0x00;

    if (cmd == QString::fromUtf8("选层")) {
        data0 = static_cast<quint8>(m_floorSpin->value() & 0x1F);
    } else if (cmd == QString::fromUtf8("开门")) {
        data2 = m_doorARadio->isChecked() ? 0x01 : 0x04;
    } else if (cmd == QString::fromUtf8("关门")) {
        data2 = m_doorARadio->isChecked() ? 0x02 : 0x08;
    }

    if (m_exclusiveCheck->isChecked()) {
        const quint8 robotAddr = static_cast<quint8>(m_exclusiveAddrSpin->value());
        data1 = (m_exclusiveCombo->currentText() == QString::fromUtf8("请求"))
                    ? static_cast<quint8>(0x10 | robotAddr)
                    : robotAddr;
    }

    QByteArray frame;
    frame.append(static_cast<char>(addr));
    frame.append(static_cast<char>(data0));
    frame.append(static_cast<char>(data1));
    frame.append(static_cast<char>(data2));
    frame.append(static_cast<char>(Protocol::crc8(frame)));

    if (!m_serial->sendData(frame)) {
        QMessageBox::warning(this, QString::fromUtf8("发送失败"), m_serial->lastError());
        return;
    }

    appendRawLog(QString::fromUtf8("TX"), frame);

    // 与 Python 版一致：把发送的指令按机器人帧回显到表格
    Protocol::RobotData echo;
    if (Protocol::parseRobotFrame(frame, &echo))
        appendRobotRow(echo);

    m_statusLabel->setText(QString::fromUtf8("已发送: %1").arg(Protocol::toHex(frame)));
}

void MainWindow::appendRawLog(const QString &direction, const QByteArray &data)
{
    LogManager::instance().logRaw(direction, data);
    appendRow(m_rawTable,
              {QDateTime::currentDateTime().toString(QString::fromUtf8("yyyy-MM-dd HH:mm:ss.zzz")),
               direction, QString::number(data.size()), Protocol::toHex(data)},
              kMaxRawRows);
}

void MainWindow::handleReceivedData(const QByteArray &data)
{
    appendRawLog(QString::fromUtf8("RX"), data);
    m_rxBuffer.append(data);

    const QVector<Protocol::ParsedFrame> frames = Protocol::extractFrames(m_rxBuffer);
    for (const Protocol::ParsedFrame &frame : frames) {
        if (frame.type == Protocol::ParsedFrame::RobotFrame) {
            Protocol::RobotData robot;
            if (Protocol::parseRobotFrame(frame.raw, &robot))
                appendRobotRow(robot);
        } else {
            Protocol::ElevatorData elevator;
            if (Protocol::parseElevatorFrame(frame.raw, &elevator)) {
                appendElevatorRow(elevator);
                checkDoorAlert(elevator);
                handleDoorTestFrame(elevator);
            }
        }
    }
}

void MainWindow::appendElevatorRow(const Protocol::ElevatorData &data)
{
    LogManager::instance().logElevator(data);
    appendRow(m_elevatorTable,
              {data.timestamp, data.addr, data.floor, data.moving, data.up, data.down,
               data.status, data.exclusive, data.doorAStatus, data.doorBStatus, data.rawData},
              kMaxDataRows);
}

void MainWindow::appendRobotRow(const Protocol::RobotData &data)
{
    LogManager::instance().logRobot(data);
    appendRow(m_robotTable,
              {data.timestamp, data.addr, data.selectedFloor, data.exclusiveReq,
               data.robotAddr, data.requestFlag,
               data.doorAOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
               data.doorAClose ? QString::fromUtf8("是") : QString::fromUtf8("否"),
               data.doorBOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
               data.doorBClose ? QString::fromUtf8("是") : QString::fromUtf8("否"),
               data.rawData},
              kMaxDataRows);
}

void MainWindow::appendAlertRow(const QString &timestamp, const QString &addr,
                                const QString &message, const QString &rawData)
{
    appendRow(m_alertTable, {timestamp, addr, message, rawData}, kMaxDataRows);
}

void MainWindow::checkDoorAlert(const Protocol::ElevatorData &data)
{
    // A、B 门同时打开：同一地址只在进入异常状态时记录一次
    const bool bothOpen = data.doorAOpen && data.doorBOpen;
    if (bothOpen && !m_doorAlertActive.contains(data.addr)) {
        m_doorAlertActive.insert(data.addr);
        const QString message = QString::fromUtf8("电梯%1 A门和B门同时打开").arg(data.addr);
        LogManager::instance().logAlert(data.timestamp, data.addr, message, data.rawData);
        appendAlertRow(data.timestamp, data.addr, message, data.rawData);
    } else if (!bothOpen) {
        m_doorAlertActive.remove(data.addr);
    }
}

void MainWindow::logTestMessage(const QString &message)
{
    if (!m_testLog)
        return;
    const QString timestamp = QDateTime::currentDateTime().toString(
        QString::fromUtf8("HH:mm:ss.zzz"));
    m_testLog->append(QString::fromUtf8("[%1] %2").arg(timestamp, message));
}

void MainWindow::startDoorTest()
{
    if (!m_serial->isOpen()) {
        QMessageBox::warning(this, QString::fromUtf8("警告"),
                             QString::fromUtf8("请先打开串口"));
        return;
    }

    const QString addrText = m_testAddrCombo->currentText().trimmed();
    bool ok = false;
    int addr = 0;
    if (addrText.startsWith(QString::fromUtf8("0x"), Qt::CaseInsensitive))
        addr = addrText.mid(2).toInt(&ok, 16);
    else
        addr = addrText.toInt(&ok, 10);

    if (!ok || addr < Protocol::VALID_ADDR_MIN || addr > Protocol::VALID_ADDR_MAX) {
        QMessageBox::warning(this, QString::fromUtf8("错误"),
                             QString::fromUtf8("电梯地址格式错误，应为 0xA0~0xAF 之间的十六进制数"));
        return;
    }

    if (m_testThread && m_testThread->isRunning())
        stopDoorTest();

    if (m_testThread) {
        m_testThread->deleteLater();
        m_testThread = nullptr;
    }

    const QChar doorType = m_testDoorARadio->isChecked() ? QLatin1Char('A') : QLatin1Char('B');
    const int exclusiveId = m_testExclusiveSpin->value();
    const int timeoutSec = m_testTimeoutSpin->value();

    m_testThread = new DoorTestThread(static_cast<quint8>(addr), doorType,
                                      exclusiveId, timeoutSec, this);
    connect(m_testThread, &DoorTestThread::statusChanged,
            this, &MainWindow::onTestStatus);
    connect(m_testThread, &DoorTestThread::cycleChanged,
            this, &MainWindow::onTestCycle);
    connect(m_testThread, &DoorTestThread::testFinished,
            this, &MainWindow::onTestFinished);
    connect(m_testThread, &DoorTestThread::testError,
            this, &MainWindow::onTestError);
    connect(m_testThread, &DoorTestThread::waitRequest,
            this, &MainWindow::onTestWaitRequest);
    // 串口只在主线程使用，测试线程通过信号请求发送
    connect(m_testThread, &DoorTestThread::txFrame, this, [this](const QByteArray &frame) {
        if (!m_serial->isOpen())
            return;
        if (m_serial->sendData(frame))
            appendRawLog(QString::fromUtf8("TX"), frame);
    });

    m_testStartButton->setEnabled(false);
    m_testStopButton->setEnabled(true);
    m_testLog->clear();
    m_testCycleLabel->setText(QString::fromUtf8("循环次数: 0"));
    m_testElevatorLabel->setText(QString::fromUtf8("等待电梯状态..."));
    logTestMessage(QString::fromUtf8("开始测试: 地址 %1, 门机 %2, 独占ID %3, 超时 %4秒")
                       .arg(addrText, QString(doorType),
                            exclusiveId > 0 ? QString::number(exclusiveId)
                                            : QString::fromUtf8("无"))
                       .arg(timeoutSec));
    m_testThread->start();
}

void MainWindow::stopDoorTest()
{
    if (m_testThread && m_testThread->isRunning()) {
        m_testThread->stop();
        m_testThread->wait(3000);
    }

    m_testStartButton->setEnabled(true);
    m_testStopButton->setEnabled(false);
    logTestMessage(QString::fromUtf8("测试已停止。"));
    m_testStatusLabel->setText(QString::fromUtf8("状态: 已停止"));
}

void MainWindow::onTestStatus(const QString &message)
{
    m_testStatusLabel->setText(QString::fromUtf8("状态: %1").arg(message));
    logTestMessage(message);
}

void MainWindow::onTestCycle(int cycle)
{
    m_testCycleLabel->setText(QString::fromUtf8("循环次数: %1").arg(cycle));
}

void MainWindow::onTestFinished()
{
    m_testStartButton->setEnabled(true);
    m_testStopButton->setEnabled(false);
    logTestMessage(QString::fromUtf8("测试正常结束。"));
    m_testStatusLabel->setText(QString::fromUtf8("状态: 结束"));
}

void MainWindow::onTestError(const QString &message)
{
    QMessageBox::critical(this, QString::fromUtf8("测试错误"), message);
    m_testStartButton->setEnabled(true);
    m_testStopButton->setEnabled(false);
    logTestMessage(QString::fromUtf8("错误: %1").arg(message));
    m_testStatusLabel->setText(QString::fromUtf8("状态: 错误"));
}

void MainWindow::onTestWaitRequest(quint8 elevatorAddr, QChar doorType, bool doorOpen)
{
    Q_UNUSED(elevatorAddr)
    Q_UNUSED(doorType)
    logTestMessage(QString::fromUtf8("开始等待 %1，超时 %2秒")
                       .arg(doorOpen ? QString::fromUtf8("开门")
                                     : QString::fromUtf8("关门"))
                       .arg(m_testTimeoutSpin->value()));
}

void MainWindow::handleDoorTestFrame(const Protocol::ElevatorData &data)
{
    if (!m_testThread || !m_testThread->isRunning())
        return;

    const QString expectedAddr = QString::fromUtf8("0x%1")
                                     .arg(QString::number(m_testThread->elevatorAddr(), 16)
                                              .toUpper()
                                              .rightJustified(2, QLatin1Char('0')));
    if (data.addr != expectedAddr)
        return;

    // 实时状态
    const QString direction = data.up == QString::fromUtf8("是")
                                  ? QString::fromUtf8("上行")
                                  : (data.down == QString::fromUtf8("是")
                                         ? QString::fromUtf8("下行")
                                         : QString::fromUtf8("静止"));
    m_testElevatorLabel->setText(
        QString::fromUtf8("地址: %1 | 楼层: %2 | 移动: %3 | 方向: %4 | A门: %5 | B门: %6")
            .arg(data.addr, data.floor, data.moving, direction,
                 data.doorAStatus, data.doorBStatus));

    const QString target = m_testThread->waitingTarget();
    if (target.isEmpty())
        return;

    const bool isDoorA = (m_testThread->doorType() == QLatin1Char('A'));
    bool achieved = false;
    if (target == QString::fromUtf8("open"))
        achieved = isDoorA ? data.doorAOpen : data.doorBOpen;
    else
        achieved = isDoorA ? data.doorAClose : data.doorBClose;

    if (achieved) {
        logTestMessage(QString::fromUtf8("收到匹配的到位信号 %1 来自 %2")
                           .arg(target, data.addr));
        m_testThread->notifyDoorState(true);
    } else {
        logTestMessage(QString::fromUtf8("收到帧 %1 但不匹配等待条件 %2 (A开:%3 A关:%4 B开:%5 B关:%6)")
                           .arg(data.addr, target,
                                data.doorAOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                                data.doorAClose ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                                data.doorBOpen ? QString::fromUtf8("是") : QString::fromUtf8("否"),
                                data.doorBClose ? QString::fromUtf8("是") : QString::fromUtf8("否")));
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopDoorTest();
    m_serial->close();
    QMainWindow::closeEvent(event);
}
