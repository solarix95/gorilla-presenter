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

SOURCES += main.cpp\
    goprgeometrybuffer.cc \
    goprpresentation.cc \
    goprplayer.cc \
    goprabstractrenderer.cc \
    goprstandardrenderer.cc \
    goprabstractsource.cc \
    goprfilesource.cc \
    goprdecktools.cc \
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

