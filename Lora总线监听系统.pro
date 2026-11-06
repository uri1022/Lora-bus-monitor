QT += core gui widgets serialport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = LoraBusMonitor
TEMPLATE = app

CONFIG += c++11

# MSVC 默认按本地代码页(936)读取源码，统一按 UTF-8 编译，避免中文字符串乱码
msvc: QMAKE_CXXFLAGS += /utf-8

DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$PWD/src

# 源文件 / 头文件 / 界面文件
SOURCES += \
    src/main.cpp \
    src/MainWindow.cpp \
    src/CommSettingsDialog.cpp \
    src/comm/SerialComm.cpp \
    src/protocol/Protocol.cpp \
    src/log/LogManager.cpp \
    src/test/DoorTestThread.cpp

HEADERS += \
    src/MainWindow.h \
    src/CommSettingsDialog.h \
    src/comm/SerialComm.h \
    src/protocol/Protocol.h \
    src/log/LogManager.h \
    src/test/DoorTestThread.h

FORMS +=

# 构建输出目录
DESTDIR = $$PWD/bin
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR = $$PWD/build/moc
UI_DIR = $$PWD/build/ui
RCC_DIR = $$PWD/build/rcc
