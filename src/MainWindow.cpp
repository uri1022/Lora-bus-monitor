#include "MainWindow.h"

#include <QCloseEvent>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_tabWidget(nullptr)
    , m_commButton(nullptr)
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

    m_commButton = new QPushButton(QStringLiteral("通信设置"), central);
    connect(m_commButton, &QPushButton::clicked, this, [this]() {
        if (m_statusLabel)
            m_statusLabel->setText(QStringLiteral("通信模块待实现"));
    });
    layout->addWidget(m_commButton);

    m_tabWidget = new QTabWidget(central);
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("电梯数据"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("机器人数据"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("告警"));
    m_tabWidget->addTab(new QWidget(m_tabWidget), QStringLiteral("全量日志"));
    layout->addWidget(m_tabWidget);

    setCentralWidget(central);

    m_statusLabel = new QLabel(QStringLiteral("未连接"), this);
    statusBar()->addWidget(m_statusLabel);
}

void MainWindow::openCommunication()
{
    // TODO: 根据通信设置打开 串口 / TCP / UDP 监听
}

void MainWindow::closeCommunication()
{
    // TODO: 停止并释放通信线程
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // TODO: 关闭通信、停止测试线程
    QMainWindow::closeEvent(event);
}
