#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "comm/SerialComm.h"

class QLabel;
class QPushButton;
class QTabWidget;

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

private:
    void setupUi();
    void updateCommState();

    // 通信
    SerialComm *m_serial;
    SerialComm::Settings m_serialSettings;

    // 界面控件
    QTabWidget *m_tabWidget;      // 电梯 / 机器人 / 告警 / 全量日志
    QPushButton *m_commButton;    // 通信设置
    QPushButton *m_openButton;    // 打开 / 关闭串口
    QLabel *m_statusLabel;        // 底部状态栏文本
};

#endif // MAINWINDOW_H
