#include "CommSettingsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

CommSettingsDialog::CommSettingsDialog(QWidget *parent)
    : QDialog(parent)
    , m_portCombo(new QComboBox(this))
    , m_baudCombo(new QComboBox(this))
{
    setWindowTitle(QString::fromUtf8("通信设置"));
    setModal(true);

    auto *mainLayout = new QVBoxLayout(this);
    auto *formLayout = new QFormLayout();

    // 串口选择 + 刷新
    m_portCombo->setEditable(true);
    m_portCombo->setMinimumWidth(220);

    auto *refreshButton = new QPushButton(QString::fromUtf8("刷新"), this);
    auto *portLayout = new QHBoxLayout();
    portLayout->addWidget(m_portCombo, 1);
    portLayout->addWidget(refreshButton);
    formLayout->addRow(QString::fromUtf8("串口："), portLayout);

    // 波特率
    m_baudCombo->addItems({QString::fromUtf8("115200"), QString::fromUtf8("9600"),
                           QString::fromUtf8("19200"), QString::fromUtf8("38400"),
                           QString::fromUtf8("57600"), QString::fromUtf8("230400"),
                           QString::fromUtf8("460800"), QString::fromUtf8("921600")});
    m_baudCombo->setCurrentText(QString::fromUtf8("115200"));
    formLayout->addRow(QString::fromUtf8("波特率："), m_baudCombo);

    mainLayout->addLayout(formLayout);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttonBox);

    connect(refreshButton, &QPushButton::clicked, this, &CommSettingsDialog::refreshPorts);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &CommSettingsDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &CommSettingsDialog::reject);

    refreshPorts();
}

void CommSettingsDialog::setSettings(const SerialComm::Settings &settings)
{
    // 串口名不在当前列表中时（如已拔出）补一条，避免设置被清空
    const int index = m_portCombo->findData(settings.portName);
    if (index >= 0)
        m_portCombo->setCurrentIndex(index);
    else if (!settings.portName.isEmpty())
        m_portCombo->setEditText(settings.portName);

    m_baudCombo->setCurrentText(QString::number(settings.baudRate));
}

SerialComm::Settings CommSettingsDialog::settings() const
{
    SerialComm::Settings result;

    // 下拉项里存的是纯串口名（COM3），手输时取编辑框文本
    const QVariant data = m_portCombo->currentData();
    result.portName = data.isValid() ? data.toString() : m_portCombo->currentText().trimmed();

    bool ok = false;
    const int baud = m_baudCombo->currentText().toInt(&ok);
    if (ok && baud > 0)
        result.baudRate = baud;

    return result;
}

void CommSettingsDialog::refreshPorts()
{
    const QString current = m_portCombo->currentData().isValid()
                                ? m_portCombo->currentData().toString()
                                : m_portCombo->currentText().trimmed();

    m_portCombo->clear();
    const QStringList ports = SerialComm::availablePorts();
    for (const QString &name : ports) {
        const QString desc = SerialComm::portDescription(name);
        const QString text = desc.isEmpty()
                                 ? name
                                 : QString::fromUtf8("%1 (%2)").arg(name, desc);
        m_portCombo->addItem(text, name);
    }

    if (ports.isEmpty())
        m_portCombo->addItem(QString::fromUtf8("无可用串口"), QString());

    // 尽量保持原选择
    const int index = m_portCombo->findData(current);
    if (index >= 0)
        m_portCombo->setCurrentIndex(index);
}
