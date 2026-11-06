#ifndef COMMSETTINGSDIALOG_H
#define COMMSETTINGSDIALOG_H

#include <QDialog>

#include "comm/SerialComm.h"

class QComboBox;

/**
 * 通信设置对话框（当前仅串口）。
 * 负责串口选择与波特率配置，确定后由调用方取 settings() 使用。
 */
class CommSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CommSettingsDialog(QWidget *parent = nullptr);

    void setSettings(const SerialComm::Settings &settings);
    SerialComm::Settings settings() const;

private slots:
    void refreshPorts();

private:
    QComboBox *m_portCombo;
    QComboBox *m_baudCombo;
};

#endif // COMMSETTINGSDIALOG_H
