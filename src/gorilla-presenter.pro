#-------------------------------------------------
#
# Project created by QtCreator 2018-11-20T20:54:01
#
#-------------------------------------------------

isEmpty(LIBQTR3D_PATH): LIBQTR3D_PATH = $$clean_path($$PWD/../../libqtr3d)
!include($$LIBQTR3D_PATH/libqtr3d.pro): error("Set LIBQTR3D_PATH to the libqtr3d checkout")
INCLUDEPATH += $$PWD
CONFIG   += debug

# Prefer an explicit include path over system installations.
opencvPaths = $$INCLUDEPATH /usr/include/opencv4 /usr/local/include/opencv4
for(opencvPath, opencvPaths) {
    exists($$opencvPath/opencv2/videoio.hpp) {
        CONFIG += with_opencv
        INCLUDEPATH *= $$opencvPath
        break()
    }
}

with_opencv {
    DEFINES += WITH_OPENCV
    LIBS += -lopencv_videoio -lopencv_core

    SOURCES += streams/gopropencvstream.cc \
               streams/gopropencvsource.cc
    HEADERS += streams/gopropencvstream.h \
               streams/gopropencvsource.h
}

TARGET = gorilla-presenter
TEMPLATE = app
QT += network

SOURCES += main.cpp\
    goprgeometrybuffer.cc \
    goprpresentation.cc \
    goprplayer.cc \
    goprabstractrenderer.cc \
    goprstandardrenderer.cc \
    goprabstractsource.cc \
    goprfilesource.cc \
    goprdecktools.cc \
    gopreditordeck.cc \
    gopraiprovider.cc \
    gopraiprovidersettings.cc \
    goprlanguage.cc \
    gopricons.cc \
    goprslideeditor.cc \
    transitions/goprtransition.cc \
    transitions/goprslidetransition.cc \
    transitions/goprcubetransition.cc \
    gopropenglviewer.cc \
    transitions/goprrotatetransition.cc \
    goprstackmodel.cc \
    goprbreakframe.cc \
    goprpresenterview.cc \
    goprcontroller.cc \
    goprlogo.cc \
    goprlogoanimation.cc \
    goprtextdocument.cc \
    streams/goprimagestream.cc

HEADERS  += \
    goprgeometrybuffer.h \
    goprpresentation.h \
    goprplayer.h \
    goprabstractrenderer.h \
    goprstandardrenderer.h \
    goprabstractsource.h \
    goprfilesource.h \
    goprdecktools.h \
    gopreditordeck.h \
    gopraiprovider.h \
    gopraiprovidersettings.h \
    goprlanguage.h \
    gopricons.h \
    transitions/goprtransition.h \
    transitions/goprslidetransition.h \
    transitions/goprcubetransition.h \
    gopropenglviewer.h \
    transitions/goprrotatetransition.h \
    goprstackmodel.h \
    goprbreakframe.h \
    goprbreakprofile.h \
    goprpresenterview.h \
    goprcontroller.h \
    goprlogo.h \
    goprlogoanimation.h \
    goprtextdocument.h \
    streams/goprimagestream.h \
    utils/about.h

FORMS    += gopreditor.ui

RESOURCES += \
    resources.qrc

TRANSLATIONS += \
    translations/gorilla-presenter_de.ts \
    translations/gorilla-presenter_en.ts

# Linux desktop integration.  The application itself remains usable without
# installing these optional metadata files (for example from a build tree).
isEmpty(PREFIX): PREFIX = /usr/local
target.path = $$PREFIX/bin
desktop.path = $$PREFIX/share/applications
desktop.files = $$PWD/../packaging/gorilla-presenter.desktop
mime.path = $$PREFIX/share/mime/packages
mime.files = $$PWD/../packaging/application-x-gorilla-presenter.xml
icon.path = $$PREFIX/share/icons/hicolor/48x48/apps
icon.files = $$PWD/resources/icons8-gorilla-50.png
INSTALLS += target desktop mime icon
