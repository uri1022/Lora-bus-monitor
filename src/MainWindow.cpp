#include "MainWindow.h"

#include "CommSettingsDialog.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_serial(new SerialComm(this))
    , m_tabWidget(nullptr)
    , m_commButton(nullptr)
    , m_openButton(nullptr)
    , m_statusLabel(nullptr)
{
    setupUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::setupUi()
{
    setWindowTitle(QStringLiteral("Lora 总线监听系统（C++/Qt）"));
    resize(1200, 800);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    // 顶部：通信设置 + 打开/关闭
    auto *toolLayout = new QHBoxLayout();
    m_commButton = new QPushButton(QStringLiteral("通信设置"), central);
    m_openButton = new QPushButton(QStringLiteral("打开串口"), central);
    toolLayout->addWidget(m_commButton);
    toolLayout->addWidget(m_openButton);
    toolLayout->addStretch(1);
    layout->addLayout(toolLayout);

    m_tabWidget = new QTabWidget(central);
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("电梯数据"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("机器人数据"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("告警"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("全量日志"));
    layout->addWidget(m_tabWidget);

    setCentralWidget(central);

    m_statusLabel = new QLabel(QStringLiteral("未连接"), this);
    statusBar()->addWidget(m_statusLabel);

    connect(m_commButton, &QPushButton::clicked, this, &MainWindow::showCommSettings);
    connect(m_openButton, &QPushButton::clicked, this, &MainWindow::toggleCommunication);
    connect(m_serial, &SerialComm::statusChanged, m_statusLabel, &QLabel::setText);
    connect(m_serial, &SerialComm::errorOccurred, this, [this](const QString &message) {
        m_statusLabel->setText(message);
    });

    updateCommState();
}

void MainWindow::showCommSettings()
{
    CommSettingsDialog dialog(this);
    dialog.setSettings(m_serialSettings);

    if (dialog.exec() != QDialog::Accepted)
        return;

    m_serialSettings = dialog.settings();
    if (m_serialSettings.portName.isEmpty()) {
        m_statusLabel->setText(QStringLiteral("未选择串口"));
        return;
    }

    m_statusLabel->setText(QStringLiteral("通信参数已保存：%1 @ %2")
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
        QMessageBox::warning(this, QStringLiteral("串口打开失败"), m_serial->lastError());

    updateCommState();
}

void MainWindow::updateCommState()
{
    m_openButton->setText(m_serial->isOpen() ? QStringLiteral("关闭串口")
                                             : QStringLiteral("打开串口"));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // TODO: 停止测试线程
    m_serial->close();
    QMainWindow::closeEvent(event);
}
