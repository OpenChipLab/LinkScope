QT       += core gui
QT       += network
QT       += serialport
QT       += core5compat
QT       += printsupport

# QCustomPlot 绘图库
INCLUDEPATH += $$PWD/qcustomplot

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11
msvc {
    QMAKE_CXXFLAGS += /utf-8
}
# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS \
    APP_VERSION=\\\"1.3.0\\\"

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    aboutwindow.cpp \
    configwindow.cpp \
    gdbprocess.cpp \
    graphwindow.cpp \
    helpwindow.cpp \
    listwindow.cpp \
    logwindow.cpp \
    main.cpp \
    mainwindow.cpp \
    openocd.cpp \
    serialocd.cpp \
    qcustomplot/qcustomplot.cpp

HEADERS += \
    aboutwindow.h \
    configwindow.h \
    gdbprocess.h \
    graphwindow.h \
    helpwindow.h \
    listwindow.h \
    logwindow.h \
    mainwindow.h \
    openocd.h \
    serialocd.h \
    vartype.h \
    qcustomplot/qcustomplot.h

FORMS += \
    aboutwindow.ui \
    configwindow.ui \
    graphwindow.ui \
    helpwindow.ui \
    listwindow.ui \
    logwindow.ui \
    mainwindow.ui

RC_ICONS = icon.ico

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

# Auto-copy gdb and openocd directories to build output after linking
# 统一 exe 输出目录，使其与 gdb/openocd 位于同一目录，构建完即可直接运行
DESTDIR = $$OUT_PWD
win32 {
    QMAKE_POST_LINK += $$quote(xcopy /s /y /i /q \"$$system_path($$PWD/gdb)\" \"$$system_path($$DESTDIR/gdb)\"$$escape_expand(\\n\\t))
    QMAKE_POST_LINK += $$quote(xcopy /s /y /i /q \"$$system_path($$PWD/openocd)\" \"$$system_path($$DESTDIR/openocd)\"$$escape_expand(\\n\\t))
} else {
    QMAKE_POST_LINK += $$quote(cp -r $$PWD/gdb $$DESTDIR/$$escape_expand(\\n\\t))
    QMAKE_POST_LINK += $$quote(cp -r $$PWD/openocd $$DESTDIR/$$escape_expand(\\n\\t))
}

RESOURCES += \
    res.qrc
