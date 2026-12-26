QT += widgets testlib

CONFIG += c++17 console testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = avatar_editor_test

SOURCES += \
    avatar_editor_test.cpp \
    ../avatareditdialog.cpp \
    ../avatarimageeditor.cpp \
    ../avatarimageutils.cpp \
    ../avatarstore.cpp

HEADERS += \
    ../avatareditdialog.h \
    ../avatarimageeditor.h \
    ../avatarimageutils.h \
    ../avatarstore.h

RESOURCES += ../rc.qrc

INCLUDEPATH += ..

msvc {
    QMAKE_CXXFLAGS += /utf-8
}
