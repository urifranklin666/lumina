QT += core gui qml quick quickcontrols2 multimedia dbus testlib
CONFIG += c++17 testcase link_pkgconfig
PKGCONFIG += egl glesv2
TARGET = lumina_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/cli.h \
    ../src/filepicker.h \
    ../src/gpurenderer.h \
    ../src/portalfilepicker.h \
    ../src/previewitem.h \
    ../src/shaderbuilder.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    lumina_tests.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/gpurenderer.cpp \
    ../src/portalfilepicker.cpp \
    ../src/previewitem.cpp \
    ../src/shaderbuilder.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/resources.qrc
