#include "MainWindow.h"

#include "CommSettingsDialog.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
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

    setupTables();

    m_tabWidget = new QTabWidget(central);
    m_tabWidget->addTab(m_elevatorTable, QString::fromUtf8("电梯数据"));
    m_tabWidget->addTab(m_robotTable, QString::fromUtf8("机器人数据"));
    m_tabWidget->addTab(m_alertTable, QString::fromUtf8("告警"));
    m_tabWidget->addTab(m_rawTable, QString::fromUtf8("全量日志"));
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

    updateCommState();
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
    m_openButton->setText(m_serial->isOpen() ? QString::fromUtf8("关闭串口")
                                             : QString::fromUtf8("打开串口"));
}

void MainWindow::appendRawLog(const QString &direction, const QByteArray &data)
{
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
            }
        }
    }
}

void MainWindow::appendElevatorRow(const Protocol::ElevatorData &data)
{
    appendRow(m_elevatorTable,
              {data.timestamp, data.addr, data.floor, data.moving, data.up, data.down,
               data.status, data.exclusive, data.doorAStatus, data.doorBStatus, data.rawData},
              kMaxDataRows);
}

void MainWindow::appendRobotRow(const Protocol::RobotData &data)
{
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
        appendAlertRow(data.timestamp, data.addr,
                       QString::fromUtf8("电梯%1 A门和B门同时打开").arg(data.addr),
                       data.rawData);
    } else if (!bothOpen) {
        m_doorAlertActive.remove(data.addr);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // TODO: 停止测试线程
    m_serial->close();
    QMainWindow::closeEvent(event);
}
