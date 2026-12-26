TEMPLATE = app
TARGET = playback-test
QT += core gui
CONFIG += console
INCLUDEPATH += ../src

SOURCES += playback.cc \
           ../src/goprabstractrenderer.cc \
           ../src/goprabstractsource.cc \
           ../src/goprfilesource.cc \
           ../src/goprplayer.cc \
           ../src/goprpresentation.cc \
           ../src/streams/goprimagestream.cc
HEADERS += ../src/goprabstractrenderer.h \
           ../src/goprabstractsource.h \
           ../src/goprplayer.h \
           ../src/goprpresentation.h \
           ../src/streams/goprimagestream.h
