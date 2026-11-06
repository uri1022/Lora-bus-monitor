import sys
import os
import time
import serial
import serial.tools.list_ports
import csv
import datetime
import socket
from typing import Dict, Tuple

from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QLabel, QComboBox, QPushButton, QTableWidget, QTableWidgetItem,
    QHeaderView, QTabWidget, QStatusBar, QMessageBox, QCheckBox,
    QGroupBox, QGridLayout, QSpinBox, QRadioButton, QButtonGroup,
    QStyle, QSplitter, QFrame, QDialog, QDialogButtonBox, QFormLayout,
    QLineEdit, QTextEdit
)
from PyQt5.QtCore import QThread, pyqtSignal, QMutex, QMutexLocker, Qt, QTimer, QDateTime, QWaitCondition
from PyQt5.QtGui import QFont

# ==================== 常量与日志路径 ====================
BAUDRATE = 115200
CRC8_POLY = 0x07
VALID_ADDR_MIN = 0xA0
VALID_ADDR_MAX = 0xAF
ONLINE_TIMEOUT = 10

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
LOG_DIR = os.path.join(BASE_DIR, "LoraLog")
if not os.path.exists(LOG_DIR):
    os.makedirs(LOG_DIR)

ELEVATOR_LOG_BASE = "elevator_log"
ROBOT_LOG_BASE = "robot_log"
ALERT_LOG_BASE = "alert_log"
LORA_LOG_BASE = "LoraLog"

elevator_csv_path = None
robot_csv_path = None
alert_csv_path = None
lora_csv_path = None
last_log_date = None

# 状态映射表
ELEVATOR_STATUS_MAP = {
    0x00: "正常", 0x01: "检修", 0x02: "相序故障", 0x03: "接地故障",
    0x04: "运行次数", 0x05: "急停故障", 0x06: "门锁故障", 0x07: "上限位故障",
    0x08: "下限位故障", 0x09: "接触器粘连故障", 0x0a: "继电器粘连故障",
    0x0b: "出站超时故障", 0x0c: "运行超时故障", 0x0d: "多站输入故障",
    0x0e: "锁梯状态", 0x0f: "变频器故障", 0xff: "未知(0xFF)",
}

EXCLUSIVE_MAP = {
    0x00: "无", 0x01: "机器人1", 0x02: "机器人2", 0x03: "机器人3",
    0x04: "机器人4", 0x05: "机器人5", 0x06: "机器人6", 0x07: "机器人7",
    0x08: "机器人8", 0x09: "机器人9", 0x0a: "机器人10", 0x0b: "机器人11",
    0x0c: "机器人12", 0x0d: "机器人13", 0x0e: "机器人14", 0x0f: "机器人15",
    0xfe: "独占异常",
}

# ==================== CRC8 ====================
def crc8(data: bytes) -> int:
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 0x80:
                crc = (crc << 1) ^ CRC8_POLY
            else:
                crc <<= 1
            crc &= 0xFF
    return crc

# ==================== 门状态解析 ====================
def get_single_door_status(open_signal: bool, close_signal: bool) -> str:
    if open_signal and close_signal:
        return "异常"
    if open_signal:
        return "开门"
    if close_signal:
        return "关门"
    return "运动中"

def parse_elevator_frame(frame: bytes) -> dict:
    addr = frame[0]
    data0 = frame[1]
    data1 = frame[2]
    data2 = frame[3]
    data3 = frame[4]
    floor = data0 & 0x1F
    moving = bool(data0 & 0x80)
    up = bool(data0 & 0x20)
    down = bool(data0 & 0x40)
    status = ELEVATOR_STATUS_MAP.get(data1, f"未知(0x{data1:02X})")
    exclusive = EXCLUSIVE_MAP.get(data2, f"未知(0x{data2:02X})")
    door_a_open = bool(data3 & 0x01)
    door_a_close = bool(data3 & 0x02)
    door_b_open = bool(data3 & 0x04)
    door_b_close = bool(data3 & 0x08)
    door_a_status = get_single_door_status(door_a_open, door_a_close)
    door_b_status = get_single_door_status(door_b_open, door_b_close)
    return {
        'timestamp': datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S.%f')[:-3],
        'addr': f'0x{addr:02X}',
        'raw_data': ' '.join([f'{b:02X}' for b in frame]),
        'floor': floor if floor != 0 else '不在平层',
        'moving': '是' if moving else '否',
        'up': '是' if up else '否',
        'down': '是' if down else '否',
        'status': status,
        'exclusive': exclusive,
        'door_a_status': door_a_status,
        'door_b_status': door_b_status,
        'door_a_open': door_a_open,
        'door_a_close': door_a_close,
        'door_b_open': door_b_open,
        'door_b_close': door_b_close,
    }

def parse_robot_frame(frame: bytes) -> dict:
    addr = frame[0]
    data0 = frame[1]
    data1 = frame[2]
    data2 = frame[3]
    selected_floor = data0 & 0x1F
    selected_floor_str = '无' if selected_floor == 0 else str(selected_floor)
    robot_addr = data1 & 0x0F
    request_flag = bool(data1 & 0x10)
    if data1 == 0x00:
        exclusive_req = '无效'
    else:
        exclusive_req = '请求' if request_flag else '取消'
    door_a_open = bool(data2 & 0x01)
    door_a_close = bool(data2 & 0x02)
    door_b_open = bool(data2 & 0x04)
    door_b_close = bool(data2 & 0x08)
    return {
        'timestamp': datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S.%f')[:-3],
        'addr': f'0x{addr:02X}',
        'raw_data': ' '.join([f'{b:02X}' for b in frame]),
        'selected_floor': selected_floor_str,
        'exclusive_req': exclusive_req,
        'robot_addr': str(robot_addr) if data1 != 0x00 else '-',
        'request_flag': '请求' if request_flag else '取消' if data1 != 0x00 else '-',
        'door_a_open': '是' if door_a_open else '否',
        'door_a_close': '是' if door_a_close else '否',
        'door_b_open': '是' if door_b_open else '否',
        'door_b_close': '是' if door_b_close else '否',
    }

# ==================== 日志分文件管理 ====================
def get_date_str():
    return datetime.datetime.now().strftime("%Y%m%d")

def get_log_path(base_name, date_str):
    return os.path.join(LOG_DIR, f"{base_name}_{date_str}.csv")

def rotate_logs_if_needed():
    global last_log_date, elevator_csv_path, robot_csv_path, alert_csv_path, lora_csv_path
    today = get_date_str()
    if last_log_date == today:
        return
    last_log_date = today
    elevator_csv_path = get_log_path(ELEVATOR_LOG_BASE, today)
    robot_csv_path = get_log_path(ROBOT_LOG_BASE, today)
    alert_csv_path = get_log_path(ALERT_LOG_BASE, today)
    lora_csv_path = get_log_path(LORA_LOG_BASE, today)

    if not os.path.isfile(elevator_csv_path):
        with open(elevator_csv_path, 'w', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([
                'Timestamp', 'Address', 'RawData', 'Floor', 'Moving',
                'Up', 'Down', 'Status', 'ExclusiveRobot',
                'DoorA_Status', 'DoorB_Status'
            ])
    if not os.path.isfile(robot_csv_path):
        with open(robot_csv_path, 'w', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([
                'Timestamp', 'Address', 'RawData', 'SelectedFloor',
                'ExclusiveRequest', 'RobotAddr', 'RequestFlag',
                'DoorA_Open', 'DoorA_Close', 'DoorB_Open', 'DoorB_Close'
            ])
    if not os.path.isfile(alert_csv_path):
        with open(alert_csv_path, 'w', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow(['Timestamp', 'Address', 'Message', 'RawData'])
    if not os.path.isfile(lora_csv_path):
        with open(lora_csv_path, 'w', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow(['Timestamp', 'Direction', 'RawData'])

def log_raw_data(direction: str, hex_str: str):
    rotate_logs_if_needed()
    timestamp = datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S.%f')[:-3]
    try:
        with open(lora_csv_path, 'a', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([timestamp, direction, hex_str])
    except Exception as e:
        print(f"写入全量日志失败: {e}")

def log_elevator_data(data: dict):
    rotate_logs_if_needed()
    try:
        with open(elevator_csv_path, 'a', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([
                data['timestamp'], data['addr'], data['raw_data'],
                data['floor'], data['moving'], data['up'], data['down'],
                data['status'], data['exclusive'],
                data['door_a_status'], data['door_b_status']
            ])
    except Exception as e:
        print(f"写入电梯CSV失败: {e}")

def log_robot_data(data: dict):
    rotate_logs_if_needed()
    try:
        with open(robot_csv_path, 'a', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([
                data['timestamp'], data['addr'], data['raw_data'],
                data['selected_floor'], data['exclusive_req'],
                data['robot_addr'], data['request_flag'],
                data['door_a_open'], data['door_a_close'],
                data['door_b_open'], data['door_b_close']
            ])
    except Exception as e:
        print(f"写入机器人CSV失败: {e}")

def log_alert(timestamp, addr, message, raw_data):
    rotate_logs_if_needed()
    try:
        with open(alert_csv_path, 'a', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow([timestamp, addr, message, raw_data])
    except Exception as e:
        print(f"写入告警CSV失败: {e}")

# ==================== 通信基类和实现 ====================
class CommunicationBase(QThread):
    data_received = pyqtSignal(bytes)
    error_occurred = pyqtSignal(str)
    status_update = pyqtSignal(str)

    def __init__(self):
        super().__init__()
        self.running = False

    def stop(self):
        self.running = False

    def send_data(self, data: bytes):
        pass

class SerialCommunication(CommunicationBase):
    def __init__(self, port, baudrate):
        super().__init__()
        self.port = port
        self.baudrate = baudrate
        self.serial_port = None

    def run(self):
        try:
            self.serial_port = serial.Serial(
                port=self.port,
                baudrate=self.baudrate,
                bytesize=serial.EIGHTBITS,
                parity=serial.PARITY_NONE,
                stopbits=serial.STOPBITS_ONE,
                timeout=0.1
            )
            self.running = True
            self.status_update.emit(f"串口已打开: {self.port}")
        except Exception as e:
            self.error_occurred.emit(f"无法打开串口: {str(e)}")
            return

        while self.running:
            try:
                if self.serial_port.in_waiting:
                    data = self.serial_port.read(self.serial_port.in_waiting)
                    self.data_received.emit(data)
                else:
                    self.msleep(10)
            except Exception as e:
                self.error_occurred.emit(f"串口读取错误: {str(e)}")
                break

        if self.serial_port and self.serial_port.is_open:
            self.serial_port.close()
        self.status_update.emit("串口已关闭")

    def send_data(self, data: bytes):
        if self.serial_port and self.serial_port.is_open and self.running:
            try:
                self.serial_port.write(data)
            except Exception as e:
                self.error_occurred.emit(f"串口发送失败: {str(e)}")

class TCPCommunication(CommunicationBase):
    def __init__(self, host, port):
        super().__init__()
        self.host = host
        self.port = port
        self.sock = None

    def run(self):
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.settimeout(1.0)
            self.sock.connect((self.host, self.port))
            self.running = True
            self.status_update.emit(f"TCP已连接: {self.host}:{self.port}")
        except Exception as e:
            self.error_occurred.emit(f"TCP连接失败: {str(e)}")
            return

        while self.running:
            try:
                data = self.sock.recv(4096)
                if data:
                    self.data_received.emit(data)
                else:
                    self.msleep(10)
            except socket.timeout:
                continue
            except Exception as e:
                self.error_occurred.emit(f"TCP接收错误: {str(e)}")
                break

        if self.sock:
            self.sock.close()
        self.status_update.emit("TCP已断开")

    def send_data(self, data: bytes):
        if self.sock and self.running:
            try:
                self.sock.sendall(data)
            except Exception as e:
                self.error_occurred.emit(f"TCP发送失败: {str(e)}")

class UDPCommunication(CommunicationBase):
    def __init__(self, host, port):
        super().__init__()
        self.host = host
        self.port = port
        self.sock = None

    def run(self):
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.sock.settimeout(1.0)
            self.sock.bind(('', 0))
            self.running = True
            self.status_update.emit(f"UDP已准备: 目标 {self.host}:{self.port}")
        except Exception as e:
            self.error_occurred.emit(f"UDP初始化失败: {str(e)}")
            return

        while self.running:
            try:
                data, addr = self.sock.recvfrom(4096)
                if data:
                    self.data_received.emit(data)
            except socket.timeout:
                continue
            except Exception as e:
                self.error_occurred.emit(f"UDP接收错误: {str(e)}")
                break

        if self.sock:
            self.sock.close()
        self.status_update.emit("UDP已关闭")

    def send_data(self, data: bytes):
        if self.sock and self.running:
            try:
                self.sock.sendto(data, (self.host, self.port))
            except Exception as e:
                self.error_occurred.emit(f"UDP发送失败: {str(e)}")

# ==================== 通信设置对话框 ====================
class CommSettingsDialog(QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("通信设置")
        self.setModal(True)
        self.setFixedSize(400, 300)

        layout = QVBoxLayout(self)

        form_layout = QFormLayout()

        self.comm_type = QComboBox()
        self.comm_type.addItems(["串口", "TCP客户端", "UDP客户端"])
        self.comm_type.currentIndexChanged.connect(self.on_comm_type_changed)
        form_layout.addRow("通信方式:", self.comm_type)

        self.port_combo = QComboBox()
        self.port_combo.setEditable(True)
        self.refresh_ports()
        form_layout.addRow("串口号:", self.port_combo)

        self.baud_combo = QComboBox()
        self.baud_combo.addItems(["115200", "9600", "19200", "38400", "57600"])
        self.baud_combo.setCurrentText("115200")
        form_layout.addRow("波特率:", self.baud_combo)

        self.ip_edit = QLineEdit("127.0.0.1")
        self.port_edit = QLineEdit("8888")
        form_layout.addRow("IP地址:", self.ip_edit)
        form_layout.addRow("端口号:", self.port_edit)

        self.enable_poll = QCheckBox("启用主动轮询")
        self.enable_poll.setChecked(True)
        form_layout.addRow(self.enable_poll)

        self.poll_interval = QSpinBox()
        self.poll_interval.setRange(1, 3600)
        self.poll_interval.setSuffix(" 秒")
        self.poll_interval.setValue(5)
        form_layout.addRow("轮询间隔:", self.poll_interval)

        self.addr_start = QSpinBox()
        self.addr_start.setRange(0xA0, 0xAF)
        self.addr_start.setDisplayIntegerBase(16)
        self.addr_start.setPrefix("0x")
        self.addr_start.setValue(0xA0)
        form_layout.addRow("起始地址:", self.addr_start)

        self.addr_end = QSpinBox()
        self.addr_end.setRange(0xA0, 0xAF)
        self.addr_end.setDisplayIntegerBase(16)
        self.addr_end.setPrefix("0x")
        self.addr_end.setValue(0xAF)
        form_layout.addRow("结束地址:", self.addr_end)

        layout.addLayout(form_layout)

        button_box = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        button_box.accepted.connect(self.accept)
        button_box.rejected.connect(self.reject)
        layout.addWidget(button_box)

        self.on_comm_type_changed(0)

    def refresh_ports(self):
        self.port_combo.clear()
        ports = serial.tools.list_ports.comports()
        for port in ports:
            self.port_combo.addItem(port.device)
        if not ports:
            self.port_combo.addItem("无可用串口")

    def on_comm_type_changed(self, index):
        is_serial = (index == 0)
        self.port_combo.setEnabled(is_serial)
        self.baud_combo.setEnabled(is_serial)
        self.ip_edit.setEnabled(not is_serial)
        self.port_edit.setEnabled(not is_serial)

    def get_settings(self):
        return {
            'comm_type': self.comm_type.currentText(),
            'serial_port': self.port_combo.currentText(),
            'baudrate': int(self.baud_combo.currentText()),
            'ip': self.ip_edit.text(),
            'port': int(self.port_edit.text()),
            'enable_poll': self.enable_poll.isChecked(),
            'poll_interval': self.poll_interval.value(),
            'addr_start': self.addr_start.value(),
            'addr_end': self.addr_end.value()
        }

# ==================== 开关门测试工作线程（循环重发指令） ====================
class DoorTestThread(QThread):
    status_signal = pyqtSignal(str)
    cycle_signal = pyqtSignal(int)
    finished_signal = pyqtSignal()
    error_signal = pyqtSignal(str)
    wait_request = pyqtSignal(int, int, int)  # (addr, door_type, door_open)
    wakeup_signal = pyqtSignal(bool)          # 主线程通知测试线程到位信号已收到

    def __init__(self, elevator_addr, door_type, exclusive_id, comm, timeout_sec=30):
        super().__init__()
        self.elevator_addr = elevator_addr
        self.door_type = door_type
        self.exclusive_id = exclusive_id
        self.comm = comm
        self.timeout_sec = timeout_sec
        self.running = True
        self._lock = QMutex()
        self.wait_mutex = QMutex()
        self.wait_condition = QWaitCondition()
        self.wait_result = False
        self.waiting_for = None  # 'open' or 'close'
        self.wakeup_signal.connect(self.on_wakeup)

    def on_wakeup(self, success):
        if self.waiting_for is not None:
            with QMutexLocker(self.wait_mutex):
                self.wait_result = success
                self.wait_condition.wakeAll()

    def stop(self):
        with QMutexLocker(self._lock):
            self.running = False
        with QMutexLocker(self.wait_mutex):
            self.wait_condition.wakeAll()

    def send_command(self, door_open: bool):
        data2 = 0x01 if door_open else 0x02
        if self.door_type == 'B':
            data2 = 0x04 if door_open else 0x08
        data1 = 0x00
        if self.exclusive_id != 0:
            data1 = 0x10 | (self.exclusive_id & 0x0F)
        frame = bytes([self.elevator_addr, 0x00, data1, data2])
        crc = crc8(frame)
        full_frame = frame + bytes([crc])
        log_raw_data('TX', ' '.join(f'{b:02X}' for b in full_frame))
        self.comm.send_data(full_frame)

    def wait_for_door_state(self, target_state: str) -> bool:
        self.waiting_for = target_state
        door_type = 1 if self.door_type == 'A' else 2
        door_open = 1 if target_state == 'open' else 0
        self.wait_request.emit(self.elevator_addr, door_type, door_open)

        start_time = time.time()
        # 立即发送第一次指令
        self.send_command(door_open=(target_state == 'open'))

        with QMutexLocker(self.wait_mutex):
            while self.running and (time.time() - start_time) < self.timeout_sec:
                # 等待条件变量，最多等待1秒（以便重发指令）
                if self.wait_condition.wait(self.wait_mutex, 1000):
                    # 被唤醒，说明收到到位信号
                    result = self.wait_result
                    self.waiting_for = None
                    return result
                else:
                    # 超时未收到信号，检查是否还在超时时间内，若是则重发指令
                    if (time.time() - start_time) < self.timeout_sec:
                        self.send_command(door_open=(target_state == 'open'))
                    else:
                        break
            self.waiting_for = None
            return False

    def run(self):
        cycle_count = 0
        while self.running:
            cycle_count += 1
            self.cycle_signal.emit(cycle_count)

            # 开门
            self.status_signal.emit(f"第{cycle_count}次循环：开始开门")
            self.wait_result = False
            start_time = datetime.datetime.now()
            if self.wait_for_door_state('open'):
                end_time = datetime.datetime.now()
                duration = (end_time - start_time).total_seconds()
                self.status_signal.emit(f"第{cycle_count}次循环：开门完成，耗时 {duration:.2f} 秒")
            else:
                self.error_signal.emit(f"第{cycle_count}次循环：开门超时（{self.timeout_sec}秒）")
                break

            if not self.running:
                break

            time.sleep(2)

            # 关门
            self.status_signal.emit(f"第{cycle_count}次循环：开始关门")
            self.wait_result = False
            start_time = datetime.datetime.now()
            if self.wait_for_door_state('close'):
                end_time = datetime.datetime.now()
                duration = (end_time - start_time).total_seconds()
                self.status_signal.emit(f"第{cycle_count}次循环：关门完成，耗时 {duration:.2f} 秒")
            else:
                self.error_signal.emit(f"第{cycle_count}次循环：关门超时（{self.timeout_sec}秒）")
                break

            if not self.running:
                break

            time.sleep(2)

        self.finished_signal.emit()

# ==================== 主窗口 ====================
class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("电梯机器人通信监控 v2.6")
        self.resize(1600, 950)
        self.setWindowIcon(self.style().standardIcon(QStyle.SP_ComputerIcon))

        # 样式表
        self.setStyleSheet("""
            QMainWindow { background-color: #f0f2f5; }
            QGroupBox { font: bold 12px; border: 1px solid #c0c4cc; border-radius: 5px; margin-top: 10px; padding-top: 10px; background-color: #ffffff; color: #1f2f3f; }
            QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px 0 5px; color: #2c3e50; }
            QLabel { color: #2c3e50; font-size: 11px; }
            QPushButton { background-color: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f6f8fa, stop:1 #e9ecef); border: 1px solid #bdc3c7; border-radius: 4px; padding: 6px 12px; color: #1a2634; font-weight: bold; }
            QPushButton:hover { background-color: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #e9ecef, stop:1 #dde1e5); border-color: #a3a9b1; }
            QPushButton:pressed { background-color: #d0d4db; }
            QPushButton:disabled { background-color: #f0f2f5; color: #a0a8b2; border-color: #d0d4db; }
            QComboBox, QSpinBox, QLineEdit { background-color: #ffffff; border: 1px solid #bdc3c7; border-radius: 3px; padding: 4px; color: #1f2f3f; }
            QComboBox::drop-down { border: none; }
            QComboBox QAbstractItemView { background-color: #ffffff; color: #1f2f3f; selection-background-color: #3498db; selection-color: white; }
            QTableWidget { background-color: #ffffff; alternate-background-color: #f8f9fa; color: #2c3e50; gridline-color: #dde1e5; selection-background-color: #3498db; selection-color: white; }
            QTableWidget::item { padding: 4px; }
            QHeaderView::section { background-color: #2c3e50; color: #ffffff; padding: 6px; border: 1px solid #1a2634; font-weight: bold; }
            QTabWidget::pane { border: 1px solid #bdc3c7; background-color: #ffffff; }
            QTabBar::tab { background-color: #e9ecef; color: #2c3e50; padding: 8px 15px; margin-right: 2px; border-top-left-radius: 4px; border-top-right-radius: 4px; }
            QTabBar::tab:selected { background-color: #3498db; color: white; }
            QTabBar::tab:hover:!selected { background-color: #d0d4db; }
            QStatusBar { background-color: #2c3e50; color: #ecf0f1; }
            QCheckBox { color: #2c3e50; }
            QRadioButton { color: #2c3e50; }
            QFrame { background-color: #ffffff; border: 1px solid #dde1e5; border-radius: 5px; }
        """)

        rotate_logs_if_needed()

        # 数据存储
        self.elevator_latest: Dict[str, Tuple[dict, float]] = {}
        self.robot_latest: Dict[str, Tuple[dict, float]] = {}
        self.elevator_freq_counter: Dict[str, int] = {}
        self.elevator_freq_avg: Dict[str, Tuple[int, float]] = {}
        self.last_alert_state: Dict[str, bool] = {}

        # 唤醒与轮询变量
        self.wakeup_enabled = True
        self.wakeup_interval = 15 * 60 * 1000
        self.idle_enabled = True
        self.idle_timeout = 5000
        self.max_idle_attempts = 10
        self.idle_attempts = 0
        self.last_rx_time = time.time()

        self.poll_enabled = True
        self.poll_interval = 5
        self.poll_timer = QTimer()
        self.poll_timer.timeout.connect(self.poll_devices)
        self.addr_start = 0xA0
        self.addr_end = 0xAF

        self.comm = None
        self.comm_params = {
            'comm_type': '串口',
            'serial_port': 'COM1',
            'baudrate': 115200,
            'ip': '127.0.0.1',
            'port': 8888,
            'enable_poll': True,
            'poll_interval': 5,
            'addr_start': 0xA0,
            'addr_end': 0xAF
        }

        # 定时器
        self.wakeup_timer = QTimer()
        self.wakeup_timer.timeout.connect(self.send_wakeup)
        self.idle_timer = QTimer()
        self.idle_timer.timeout.connect(self.check_idle_timeout)

        # UI
        central = QWidget()
        self.setCentralWidget(central)
        main_layout = QVBoxLayout(central)
        main_layout.setSpacing(8)
        main_layout.setContentsMargins(10, 10, 10, 10)

        # 顶部控制栏
        top_frame = QFrame()
        top_frame.setFrameShape(QFrame.StyledPanel)
        top_layout = QHBoxLayout(top_frame)
        top_layout.setContentsMargins(10, 5, 10, 5)

        self.comm_status_label = QLabel("通信: 未连接")
        top_layout.addWidget(self.comm_status_label)

        self.comm_setting_btn = QPushButton(self.style().standardIcon(QStyle.SP_FileDialogDetailedView), "通信设置")
        self.comm_setting_btn.clicked.connect(self.show_comm_settings)
        top_layout.addWidget(self.comm_setting_btn)

        self.open_btn = QPushButton(self.style().standardIcon(QStyle.SP_MediaPlay), "打开通信")
        self.open_btn.clicked.connect(self.toggle_communication)
        top_layout.addWidget(self.open_btn)

        top_layout.addStretch()

        self.clear_btn = QPushButton(self.style().standardIcon(QStyle.SP_TrashIcon), "清空表格")
        self.clear_btn.clicked.connect(self.clear_tables)
        top_layout.addWidget(self.clear_btn)

        self.auto_scroll_cb = QCheckBox("自动滚屏")
        self.auto_scroll_cb.setChecked(True)
        top_layout.addWidget(self.auto_scroll_cb)

        main_layout.addWidget(top_frame)

        # 标签页
        self.tabs = QTabWidget()
        main_layout.addWidget(self.tabs)

        # 监控标签页
        monitor_tab = QWidget()
        monitor_layout = QVBoxLayout(monitor_tab)

        splitter = QSplitter(Qt.Horizontal)
        splitter.setHandleWidth(2)
        splitter.setStyleSheet("QSplitter::handle { background-color: #bdc3c7; }")

        elev_group = QGroupBox("🚀 电梯在线状态")
        elev_layout = QVBoxLayout(elev_group)
        self.elev_online_table = QTableWidget()
        self.elev_online_table.setColumnCount(10)
        self.elev_online_table.setHorizontalHeaderLabels([
            "地址", "楼层", "移动", "方向", "状态", "独占", "A门", "B门", "最近频", "平均频"
        ])
        self.elev_online_table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.elev_online_table.setAlternatingRowColors(True)
        self.elev_online_table.setSortingEnabled(True)
        elev_layout.addWidget(self.elev_online_table)

        robot_group = QGroupBox("🤖 机器人在线状态")
        robot_layout = QVBoxLayout(robot_group)
        self.robot_online_table = QTableWidget()
        self.robot_online_table.setColumnCount(9)
        self.robot_online_table.setHorizontalHeaderLabels([
            "地址", "选层", "独占请求", "机器人地址", "请求标志", "A门开", "A门关", "B门开", "B门关"
        ])
        self.robot_online_table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.robot_online_table.setAlternatingRowColors(True)
        self.robot_online_table.setSortingEnabled(True)
        robot_layout.addWidget(self.robot_online_table)

        splitter.addWidget(elev_group)
        splitter.addWidget(robot_group)
        splitter.setSizes([800, 700])
        monitor_layout.addWidget(splitter)

        # 指令发送面板
        send_group = QGroupBox("📡 模拟机器人发送指令")
        send_layout = QGridLayout(send_group)

        send_layout.addWidget(QLabel("目标地址:"), 0, 0)
        self.addr_combo = QComboBox()
        self.addr_combo.addItems(["0xA0", "0xA1", "0xA2", "0xA3"])
        self.addr_combo.setEditable(True)
        send_layout.addWidget(self.addr_combo, 0, 1)

        send_layout.addWidget(QLabel("指令类型:"), 1, 0)
        self.cmd_type = QComboBox()
        self.cmd_type.addItems(["选层", "开门", "关门"])
        self.cmd_type.currentIndexChanged.connect(self.on_cmd_type_changed)
        send_layout.addWidget(self.cmd_type, 1, 1)

        self.param_widget = QWidget()
        self.param_layout = QHBoxLayout(self.param_widget)
        self.param_layout.setContentsMargins(0, 0, 0, 0)

        self.floor_spin = QSpinBox()
        self.floor_spin.setRange(0, 31)
        self.floor_spin.setValue(1)
        self.floor_spin.setPrefix("楼层 ")
        self.param_layout.addWidget(self.floor_spin)

        self.door_a_radio = QRadioButton("A门")
        self.door_b_radio = QRadioButton("B门")
        self.door_a_radio.setChecked(True)
        self.door_group = QButtonGroup()
        self.door_group.addButton(self.door_a_radio)
        self.door_group.addButton(self.door_b_radio)
        self.param_layout.addWidget(self.door_a_radio)
        self.param_layout.addWidget(self.door_b_radio)

        send_layout.addWidget(self.param_widget, 2, 0, 1, 2)

        exclusive_widget = QWidget()
        exclusive_layout = QHBoxLayout(exclusive_widget)
        exclusive_layout.setContentsMargins(0, 0, 0, 0)

        self.exclusive_cb = QCheckBox("启用独占")
        self.exclusive_cb.toggled.connect(self.on_exclusive_toggled)
        exclusive_layout.addWidget(self.exclusive_cb)

        self.exclusive_op = QComboBox()
        self.exclusive_op.addItems(["请求", "取消"])
        self.exclusive_op.setEnabled(False)
        exclusive_layout.addWidget(self.exclusive_op)

        self.exclusive_addr = QSpinBox()
        self.exclusive_addr.setRange(1, 15)
        self.exclusive_addr.setValue(1)
        self.exclusive_addr.setEnabled(False)
        exclusive_layout.addWidget(self.exclusive_addr)

        send_layout.addWidget(exclusive_widget, 3, 0, 1, 2)

        self.send_btn = QPushButton(self.style().standardIcon(QStyle.SP_ArrowRight), "发送指令")
        self.send_btn.clicked.connect(self.send_command)
        self.send_btn.setEnabled(False)
        self.send_btn.setMinimumHeight(35)
        send_layout.addWidget(self.send_btn, 4, 0, 1, 2)

        monitor_layout.addWidget(send_group)

        # 历史数据表格
        self.elevator_table = QTableWidget()
        self.elevator_table.setColumnCount(11)
        self.elevator_table.setHorizontalHeaderLabels([
            "时间戳", "地址", "楼层", "移动", "上行", "下行", "电梯状态",
            "独占", "A门状态", "B门状态", "原始数据"
        ])
        self.elevator_table.horizontalHeader().setSectionResizeMode(QHeaderView.Interactive)
        self.elevator_table.setAlternatingRowColors(True)
        monitor_layout.addWidget(self.elevator_table)

        self.robot_table = QTableWidget()
        self.robot_table.setColumnCount(11)
        self.robot_table.setHorizontalHeaderLabels([
            "时间戳", "地址", "选层", "独占请求", "机器人地址", "请求标志",
            "A门开", "A门关", "B门开", "B门关", "原始数据"
        ])
        self.robot_table.horizontalHeader().setSectionResizeMode(QHeaderView.Interactive)
        self.robot_table.setAlternatingRowColors(True)
        monitor_layout.addWidget(self.robot_table)

        self.tabs.addTab(monitor_tab, "监控")

        # 测试标签页
        test_tab = QWidget()
        test_layout = QVBoxLayout(test_tab)

        test_params_group = QGroupBox("测试参数设置")
        params_layout = QGridLayout(test_params_group)

        params_layout.addWidget(QLabel("电梯地址:"), 0, 0)
        self.test_addr = QComboBox()
        self.test_addr.addItems(["0xA0", "0xA1", "0xA2", "0xA3"])
        self.test_addr.setEditable(True)
        params_layout.addWidget(self.test_addr, 0, 1)

        params_layout.addWidget(QLabel("门机选择:"), 1, 0)
        self.test_door_a = QRadioButton("A门")
        self.test_door_b = QRadioButton("B门")
        self.test_door_a.setChecked(True)
        test_door_group = QButtonGroup()
        test_door_group.addButton(self.test_door_a)
        test_door_group.addButton(self.test_door_b)
        params_layout.addWidget(self.test_door_a, 1, 1)
        params_layout.addWidget(self.test_door_b, 1, 2)

        params_layout.addWidget(QLabel("独占ID (1-15, 0=不使用):"), 2, 0)
        self.test_exclusive = QSpinBox()
        self.test_exclusive.setRange(0, 15)
        self.test_exclusive.setValue(0)
        params_layout.addWidget(self.test_exclusive, 2, 1)

        params_layout.addWidget(QLabel("动作超时(秒):"), 3, 0)
        self.test_timeout = QSpinBox()
        self.test_timeout.setRange(1, 120)
        self.test_timeout.setValue(30)
        params_layout.addWidget(self.test_timeout, 3, 1)

        test_layout.addWidget(test_params_group)

        test_status_group = QGroupBox("测试中实时状态")
        status_layout = QGridLayout(test_status_group)
        self.test_elev_status_label = QLabel("等待测试开始")
        status_layout.addWidget(self.test_elev_status_label, 0, 0, 1, 2)
        test_layout.addWidget(test_status_group)

        test_ctrl_group = QGroupBox("测试控制")
        ctrl_layout = QVBoxLayout(test_ctrl_group)

        self.test_start_btn = QPushButton("开始测试")
        self.test_start_btn.clicked.connect(self.start_door_test)
        self.test_stop_btn = QPushButton("停止测试")
        self.test_stop_btn.clicked.connect(self.stop_door_test)
        self.test_stop_btn.setEnabled(False)
        btn_layout = QHBoxLayout()
        btn_layout.addWidget(self.test_start_btn)
        btn_layout.addWidget(self.test_stop_btn)
        ctrl_layout.addLayout(btn_layout)

        self.test_status_label = QLabel("状态: 未开始")
        self.test_cycle_label = QLabel("循环次数: 0")
        ctrl_layout.addWidget(self.test_status_label)
        ctrl_layout.addWidget(self.test_cycle_label)

        test_layout.addWidget(test_ctrl_group)

        self.test_log = QTextEdit()
        self.test_log.setReadOnly(True)
        self.test_log.setMaximumHeight(200)
        test_layout.addWidget(QLabel("测试日志:"))
        test_layout.addWidget(self.test_log)

        self.tabs.addTab(test_tab, "开关门测试")

        # 状态栏
        self.status_bar = QStatusBar()
        self.setStatusBar(self.status_bar)
        self.status_bar.showMessage("就绪")

        self.elevator_count = 0
        self.robot_count = 0
        self.status_label = QLabel("电梯帧:0  机器人帧:0")
        self.time_label = QLabel()
        self.status_bar.addPermanentWidget(self.status_label)
        self.status_bar.addPermanentWidget(self.time_label)

        # 定时器
        self.online_timer = QTimer()
        self.online_timer.timeout.connect(self.update_online_status)
        self.online_timer.start(1000)

        self.clock_timer = QTimer()
        self.clock_timer.timeout.connect(self.update_time)
        self.clock_timer.start(1000)

        # 测试线程
        self.test_thread = None
        self.on_cmd_type_changed(0)

    # ---------- 辅助方法：带时间戳的测试日志 ----------
    def log_test_message(self, msg: str):
        timestamp = datetime.datetime.now().strftime("[%H:%M:%S.%f]")[:-3]
        self.test_log.append(f"{timestamp} {msg}")

    # ---------- 原有功能 ----------
    def show_comm_settings(self):
        dlg = CommSettingsDialog(self)
        dlg.comm_type.setCurrentText(self.comm_params['comm_type'])
        dlg.port_combo.setEditText(self.comm_params.get('serial_port', ''))
        dlg.baud_combo.setCurrentText(str(self.comm_params.get('baudrate', 115200)))
        dlg.ip_edit.setText(self.comm_params.get('ip', '127.0.0.1'))
        dlg.port_edit.setText(str(self.comm_params.get('port', 8888)))
        dlg.enable_poll.setChecked(self.comm_params.get('enable_poll', True))
        dlg.poll_interval.setValue(self.comm_params.get('poll_interval', 5))
        dlg.addr_start.setValue(self.comm_params.get('addr_start', 0xA0))
        dlg.addr_end.setValue(self.comm_params.get('addr_end', 0xAF))
        if dlg.exec_() == QDialog.Accepted:
            self.comm_params = dlg.get_settings()
            if self.comm and self.comm.isRunning():
                self.close_communication()
                self.open_communication()

    def toggle_communication(self):
        if self.comm and self.comm.isRunning():
            self.close_communication()
        else:
            self.open_communication()

    def open_communication(self):
        if self.comm_params['comm_type'] == "串口":
            self.comm = SerialCommunication(
                self.comm_params['serial_port'],
                self.comm_params['baudrate']
            )
        elif self.comm_params['comm_type'] == "TCP客户端":
            self.comm = TCPCommunication(
                self.comm_params['ip'],
                self.comm_params['port']
            )
        elif self.comm_params['comm_type'] == "UDP客户端":
            self.comm = UDPCommunication(
                self.comm_params['ip'],
                self.comm_params['port']
            )
        else:
            return

        self.comm.data_received.connect(self.on_raw_data)
        self.comm.error_occurred.connect(self.on_error)
        self.comm.status_update.connect(self.on_status_update)
        self.comm.start()
        self.open_btn.setText("关闭通信")
        self.open_btn.setIcon(self.style().standardIcon(QStyle.SP_MediaStop))
        self.send_btn.setEnabled(True)

        self.start_wakeup_timers()
        if self.comm_params['enable_poll']:
            self.poll_enabled = True
            self.poll_interval = self.comm_params['poll_interval']
            self.addr_start = self.comm_params['addr_start']
            self.addr_end = self.comm_params['addr_end']
            self.poll_timer.start(self.poll_interval * 1000)
        else:
            self.poll_timer.stop()

    def close_communication(self):
        if self.comm:
            self.comm.stop()
            self.comm.wait()
            self.comm = None
        self.open_btn.setText("打开通信")
        self.open_btn.setIcon(self.style().standardIcon(QStyle.SP_MediaPlay))
        self.send_btn.setEnabled(False)
        self.wakeup_timer.stop()
        self.idle_timer.stop()
        self.poll_timer.stop()

    def on_raw_data(self, data: bytes):
        hex_str = ' '.join(f'{b:02X}' for b in data)
        log_raw_data('RX', hex_str)
        self.last_rx_time = time.time()
        self.idle_attempts = 0
        self.process_received_data(data)

    def process_received_data(self, data: bytes):
        if not hasattr(self, 'buffer'):
            self.buffer = bytearray()
        self.buffer.extend(data)
        self._parse_buffer()

    def _parse_buffer(self):
        i = 0
        while i < len(self.buffer):
            if VALID_ADDR_MIN <= self.buffer[i] <= VALID_ADDR_MAX:
                if i + 5 <= len(self.buffer):
                    frame = self.buffer[i:i+5]
                    if crc8(frame[:4]) == frame[4]:
                        parsed = parse_robot_frame(frame)
                        self.on_robot_data(parsed)
                        del self.buffer[i:i+5]
                        continue
                if i + 6 <= len(self.buffer):
                    frame = self.buffer[i:i+6]
                    if crc8(frame[:5]) == frame[5]:
                        parsed = parse_elevator_frame(frame)
                        self.on_elevator_data(parsed)
                        del self.buffer[i:i+6]
                        continue
                i += 1
            else:
                i += 1

    def poll_devices(self):
        if not self.comm or not self.comm.isRunning():
            return
        for addr in range(self.addr_start, self.addr_end + 1):
            frame = bytes([addr, 0x00, 0x00, 0x00])
            crc = crc8(frame)
            full_frame = frame + bytes([crc])
            self.comm.send_data(full_frame)
            log_raw_data('TX', ' '.join(f'{b:02X}' for b in full_frame))
            time.sleep(0.05)
        self.status_bar.showMessage(f"轮询完成，发送了{self.addr_end - self.addr_start + 1}个查询帧", 3000)

    def start_wakeup_timers(self):
        if self.wakeup_enabled:
            self.wakeup_timer.start(self.wakeup_interval)
        if self.idle_enabled:
            self.last_rx_time = time.time()
            self.idle_attempts = 0
            self.idle_timer.start(self.idle_timeout)

    def send_wakeup(self):
        if not self.comm or not self.comm.isRunning():
            return
        wakeup_data = bytes([0x00] * 6)
        self.comm.send_data(wakeup_data)
        log_raw_data('TX', ' '.join(f'{b:02X}' for b in wakeup_data))
        self.status_bar.showMessage(f"唤醒模块: 发送 6个0x00", 3000)

    def check_idle_timeout(self):
        if not self.idle_enabled or not self.comm or not self.comm.isRunning():
            return
        now = time.time()
        if now - self.last_rx_time > self.idle_timeout / 1000.0:
            if self.idle_attempts < self.max_idle_attempts:
                self.send_wakeup()
                self.idle_attempts += 1
                self.status_bar.showMessage(f"空闲超时，第{self.idle_attempts}次尝试唤醒", 3000)
            else:
                self.idle_timer.stop()
                QMessageBox.warning(self, "唤醒失败", f"已连续{self.max_idle_attempts}次未收到数据，请检查通信链路。")
        else:
            self.idle_attempts = 0

    def on_elevator_data(self, data):
        self.elevator_count += 1
        self.update_status_label()
        addr = data['addr']
        self.elevator_freq_counter[addr] = self.elevator_freq_counter.get(addr, 0) + 1
        if addr not in self.elevator_freq_avg:
            self.elevator_freq_avg[addr] = (0, time.time())
        total, start = self.elevator_freq_avg[addr]
        self.elevator_freq_avg[addr] = (total + 1, start)
        now = datetime.datetime.now().timestamp()
        self.elevator_latest[addr] = (data, now)

        # 检查AB门同时开
        if data['door_a_open'] and data['door_b_open'] and not self.last_alert_state.get(addr, False):
            self.last_alert_state[addr] = True
            QMessageBox.warning(self, "门异常告警",
                f"电梯 {addr} 检测到A门和B门同时打开！\n时间: {data['timestamp']}\n原始数据: {data['raw_data']}")
            log_alert(data['timestamp'], addr, f"电梯{addr} A门和B门同时打开", data['raw_data'])
        elif not (data['door_a_open'] and data['door_b_open']) and self.last_alert_state.get(addr, False):
            self.last_alert_state[addr] = False

        # 处理测试等待
        if self.test_thread and self.test_thread.isRunning():
            target = self.test_thread.waiting_for
            if target is not None and addr == f'0x{self.test_thread.elevator_addr:02X}':
                achieved = False
                if target == 'open':
                    if self.test_thread.door_type == 'A' and data['door_a_open']:
                        achieved = True
                    elif self.test_thread.door_type == 'B' and data['door_b_open']:
                        achieved = True
                elif target == 'close':
                    if self.test_thread.door_type == 'A' and data['door_a_close']:
                        achieved = True
                    elif self.test_thread.door_type == 'B' and data['door_b_close']:
                        achieved = True
                if achieved:
                    self.log_test_message(f"收到匹配的到位信号 {target} 来自 {addr}")
                    self.test_thread.wakeup_signal.emit(True)
                else:
                    self.log_test_message(f"收到帧 {addr} 但不匹配等待条件 {target} (A开:{data['door_a_open']} A关:{data['door_a_close']} B开:{data['door_b_open']} B关:{data['door_b_close']})")

        # 更新实时状态显示
        if self.test_thread and self.test_thread.isRunning() and addr == f'0x{self.test_thread.elevator_addr:02X}':
            status_str = f"地址: {addr} | 楼层: {data['floor']} | 移动: {data['moving']} | 方向: {'上行' if data['up']=='是' else '下行' if data['down']=='是' else '静止'} | A门: {data['door_a_status']} | B门: {data['door_b_status']}"
            self.test_elev_status_label.setText(status_str)

        log_elevator_data(data)

        row = self.elevator_table.rowCount()
        self.elevator_table.insertRow(row)
        self.elevator_table.setItem(row, 0, QTableWidgetItem(data['timestamp']))
        self.elevator_table.setItem(row, 1, QTableWidgetItem(data['addr']))
        self.elevator_table.setItem(row, 2, QTableWidgetItem(str(data['floor'])))
        self.elevator_table.setItem(row, 3, QTableWidgetItem(data['moving']))
        self.elevator_table.setItem(row, 4, QTableWidgetItem(data['up']))
        self.elevator_table.setItem(row, 5, QTableWidgetItem(data['down']))
        self.elevator_table.setItem(row, 6, QTableWidgetItem(data['status']))
        self.elevator_table.setItem(row, 7, QTableWidgetItem(data['exclusive']))
        self.elevator_table.setItem(row, 8, QTableWidgetItem(data['door_a_status']))
        self.elevator_table.setItem(row, 9, QTableWidgetItem(data['door_b_status']))
        self.elevator_table.setItem(row, 10, QTableWidgetItem(data['raw_data']))
        if self.auto_scroll_cb.isChecked():
            self.elevator_table.scrollToBottom()

    def on_robot_data(self, data):
        self.robot_count += 1
        self.update_status_label()
        addr = data['addr']
        now = datetime.datetime.now().timestamp()
        self.robot_latest[addr] = (data, now)
        log_robot_data(data)

        row = self.robot_table.rowCount()
        self.robot_table.insertRow(row)
        self.robot_table.setItem(row, 0, QTableWidgetItem(data['timestamp']))
        self.robot_table.setItem(row, 1, QTableWidgetItem(data['addr']))
        self.robot_table.setItem(row, 2, QTableWidgetItem(data['selected_floor']))
        self.robot_table.setItem(row, 3, QTableWidgetItem(data['exclusive_req']))
        self.robot_table.setItem(row, 4, QTableWidgetItem(data['robot_addr']))
        self.robot_table.setItem(row, 5, QTableWidgetItem(data['request_flag']))
        self.robot_table.setItem(row, 6, QTableWidgetItem(data['door_a_open']))
        self.robot_table.setItem(row, 7, QTableWidgetItem(data['door_a_close']))
        self.robot_table.setItem(row, 8, QTableWidgetItem(data['door_b_open']))
        self.robot_table.setItem(row, 9, QTableWidgetItem(data['door_b_close']))
        self.robot_table.setItem(row, 10, QTableWidgetItem(data['raw_data']))
        if self.auto_scroll_cb.isChecked():
            self.robot_table.scrollToBottom()

    def update_online_status(self):
        now = datetime.datetime.now().timestamp()
        cutoff = now - ONLINE_TIMEOUT
        self.elev_online_table.setRowCount(0)
        for addr, (data, ts) in self.elevator_latest.items():
            if ts >= cutoff:
                row = self.elev_online_table.rowCount()
                self.elev_online_table.insertRow(row)
                self.elev_online_table.setItem(row, 0, QTableWidgetItem(addr))
                self.elev_online_table.setItem(row, 1, QTableWidgetItem(str(data['floor'])))
                self.elev_online_table.setItem(row, 2, QTableWidgetItem(data['moving']))
                direction = "上行" if data['up'] == '是' else ("下行" if data['down'] == '是' else "静止")
                self.elev_online_table.setItem(row, 3, QTableWidgetItem(direction))
                self.elev_online_table.setItem(row, 4, QTableWidgetItem(data['status']))
                self.elev_online_table.setItem(row, 5, QTableWidgetItem(data['exclusive']))
                self.elev_online_table.setItem(row, 6, QTableWidgetItem(data['door_a_status']))
                self.elev_online_table.setItem(row, 7, QTableWidgetItem(data['door_b_status']))
                recent_freq = self.elevator_freq_counter.get(addr, 0)
                self.elev_online_table.setItem(row, 8, QTableWidgetItem(str(recent_freq)))
                if addr in self.elevator_freq_avg:
                    total, start = self.elevator_freq_avg[addr]
                    elapsed = now - start
                    avg_freq = total / elapsed if elapsed > 0 else 0
                    self.elev_online_table.setItem(row, 9, QTableWidgetItem(f"{avg_freq:.2f}"))
                else:
                    self.elev_online_table.setItem(row, 9, QTableWidgetItem("0.00"))
        self.elevator_freq_counter.clear()

        self.robot_online_table.setRowCount(0)
        for addr, (data, ts) in self.robot_latest.items():
            if ts >= cutoff:
                row = self.robot_online_table.rowCount()
                self.robot_online_table.insertRow(row)
                self.robot_online_table.setItem(row, 0, QTableWidgetItem(addr))
                self.robot_online_table.setItem(row, 1, QTableWidgetItem(data['selected_floor']))
                self.robot_online_table.setItem(row, 2, QTableWidgetItem(data['exclusive_req']))
                self.robot_online_table.setItem(row, 3, QTableWidgetItem(data['robot_addr']))
                self.robot_online_table.setItem(row, 4, QTableWidgetItem(data['request_flag']))
                self.robot_online_table.setItem(row, 5, QTableWidgetItem(data['door_a_open']))
                self.robot_online_table.setItem(row, 6, QTableWidgetItem(data['door_a_close']))
                self.robot_online_table.setItem(row, 7, QTableWidgetItem(data['door_b_open']))
                self.robot_online_table.setItem(row, 8, QTableWidgetItem(data['door_b_close']))

    def on_cmd_type_changed(self, index):
        self.floor_spin.hide()
        self.door_a_radio.hide()
        self.door_b_radio.hide()
        cmd = self.cmd_type.currentText()
        if cmd == "选层":
            self.floor_spin.show()
        elif cmd in ["开门", "关门"]:
            self.door_a_radio.show()
            self.door_b_radio.show()

    def on_exclusive_toggled(self, checked):
        self.exclusive_op.setEnabled(checked)
        self.exclusive_addr.setEnabled(checked)

    def send_command(self):
        if not self.comm or not self.comm.isRunning():
            QMessageBox.warning(self, "警告", "请先打开通信")
            return
        addr_text = self.addr_combo.currentText().strip()
        try:
            if addr_text.startswith("0x"):
                addr = int(addr_text, 16)
            else:
                addr = int(addr_text)
            if addr < VALID_ADDR_MIN or addr > VALID_ADDR_MAX:
                raise ValueError
        except:
            QMessageBox.warning(self, "错误", "地址格式错误，应为0xA0~0xAF之间的十六进制数")
            return

        cmd = self.cmd_type.currentText()
        data0 = 0x00
        data1 = 0x00
        data2 = 0x00
        if cmd == "选层":
            data0 = self.floor_spin.value() & 0x1F
        elif cmd == "开门":
            data2 = 0x01 if self.door_a_radio.isChecked() else 0x04
        elif cmd == "关门":
            data2 = 0x02 if self.door_a_radio.isChecked() else 0x08

        if self.exclusive_cb.isChecked():
            addr_val = self.exclusive_addr.value()
            if self.exclusive_op.currentText() == "请求":
                data1 = 0x10 | addr_val
            else:
                data1 = addr_val

        frame = bytes([addr, data0, data1, data2])
        crc = crc8(frame)
        full_frame = frame + bytes([crc])
        self.comm.send_data(full_frame)
        log_raw_data('TX', ' '.join(f'{b:02X}' for b in full_frame))
        parsed = parse_robot_frame(full_frame)
        self.on_robot_data(parsed)
        self.status_bar.showMessage(f"已发送: {' '.join(f'{b:02X}' for b in full_frame)}", 3000)

    def on_error(self, msg):
        QMessageBox.critical(self, "错误", msg)
        self.close_communication()

    def on_status_update(self, msg):
        self.status_bar.showMessage(msg, 3000)
        self.comm_status_label.setText(f"通信: {msg}")

    def update_status_label(self):
        self.status_label.setText(f"电梯帧:{self.elevator_count}  机器人帧:{self.robot_count}")

    def update_time(self):
        current = QDateTime.currentDateTime().toString("yyyy-MM-dd hh:mm:ss")
        self.time_label.setText(current)

    def clear_tables(self):
        self.elevator_table.setRowCount(0)
        self.robot_table.setRowCount(0)
        self.elevator_count = 0
        self.robot_count = 0
        self.update_status_label()

    # ---------- 开关门测试 ----------
    def start_door_test(self):
        if not self.comm or not self.comm.isRunning():
            QMessageBox.warning(self, "警告", "请先打开通信")
            return

        addr_text = self.test_addr.currentText().strip()
        try:
            if addr_text.startswith("0x"):
                addr = int(addr_text, 16)
            else:
                addr = int(addr_text)
            if addr < VALID_ADDR_MIN or addr > VALID_ADDR_MAX:
                raise ValueError
        except:
            QMessageBox.warning(self, "错误", "电梯地址格式错误，应为0xA0~0xAF之间的十六进制数")
            return

        door_type = 'A' if self.test_door_a.isChecked() else 'B'
        exclusive_id = self.test_exclusive.value()
        timeout_sec = self.test_timeout.value()

        if self.test_thread and self.test_thread.isRunning():
            self.stop_door_test()

        self.test_thread = DoorTestThread(addr, door_type, exclusive_id, self.comm, timeout_sec)
        self.test_thread.status_signal.connect(self.update_test_status)
        self.test_thread.cycle_signal.connect(self.update_test_cycle)
        self.test_thread.finished_signal.connect(self.test_finished)
        self.test_thread.error_signal.connect(self.test_error)
        self.test_thread.wait_request.connect(self.on_test_wait_request)

        self.test_start_btn.setEnabled(False)
        self.test_stop_btn.setEnabled(True)
        self.test_log.clear()
        self.log_test_message(f"开始测试: 地址 {addr_text}, 门机 {door_type}, 独占ID {exclusive_id if exclusive_id>0 else '无'}, 超时 {timeout_sec}秒")
        self.test_cycle_label.setText("循环次数: 0")
        self.test_elev_status_label.setText("等待电梯状态...")
        self.test_thread.start()

    def stop_door_test(self):
        if self.test_thread and self.test_thread.isRunning():
            self.test_thread.stop()
            self.test_thread.wait()
        self.test_start_btn.setEnabled(True)
        self.test_stop_btn.setEnabled(False)
        self.log_test_message("测试已停止。")
        self.test_status_label.setText("状态: 已停止")

    def update_test_status(self, msg):
        self.test_status_label.setText(f"状态: {msg}")
        self.log_test_message(msg)

    def update_test_cycle(self, cycle):
        self.test_cycle_label.setText(f"循环次数: {cycle}")

    def test_finished(self):
        self.test_start_btn.setEnabled(True)
        self.test_stop_btn.setEnabled(False)
        self.log_test_message("测试正常结束。")
        self.test_status_label.setText("状态: 结束")

    def test_error(self, err_msg):
        QMessageBox.critical(self, "测试错误", err_msg)
        self.test_start_btn.setEnabled(True)
        self.test_stop_btn.setEnabled(False)
        self.log_test_message(f"错误: {err_msg}")
        self.test_status_label.setText("状态: 错误")

    def on_test_wait_request(self, elevator_addr, door_type, door_open):
        target = '开门' if door_open else '关门'
        self.log_test_message(f"开始等待 {target}，超时 {self.test_timeout.value()}秒")

    def closeEvent(self, event):
        self.stop_door_test()
        self.close_communication()
        self.online_timer.stop()
        self.clock_timer.stop()
        self.wakeup_timer.stop()
        self.idle_timer.stop()
        self.poll_timer.stop()
        event.accept()

# ==================== 程序入口 ====================
if __name__ == '__main__':
    app = QApplication(sys.argv)
    app.setFont(QFont("Microsoft YaHei", 9))
    window = MainWindow()
    window.show()
    sys.exit(app.exec_())