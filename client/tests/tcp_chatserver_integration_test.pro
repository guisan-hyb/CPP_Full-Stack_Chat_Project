QT += core network widgets testlib
CONFIG += console c++17 testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = tcp_chatserver_integration_test

INCLUDEPATH += ..

SOURCES += \
    tcp_chatserver_integration_test.cpp \
    ../global.cpp \
    ../tcpmgr.cpp \
    ../userdata.cpp \
    ../usermgr.cpp

HEADERS += \
    ../tcpmgr.h \
    ../userdata.h \
    ../usermgr.h
