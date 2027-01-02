TEMPLATE = app
TARGET = playback-test
QT += core gui network
CONFIG += console
INCLUDEPATH += ../src

SOURCES += playback.cc \
           ../src/goprabstractrenderer.cc \
           ../src/goprabstractsource.cc \
           ../src/goprfilesource.cc \
           ../src/gopreditordeck.cc \
           ../src/gopraiprovider.cc \
           ../src/goprstandardrenderer.cc \
           ../src/goprtextdocument.cc \
           ../src/goprplayer.cc \
           ../src/goprpresentation.cc \
           ../src/streams/goprimagestream.cc
HEADERS += ../src/goprabstractrenderer.h \
           ../src/goprabstractsource.h \
           ../src/gopreditordeck.h \
           ../src/gopraiprovider.h \
           ../src/goprstandardrenderer.h \
           ../src/goprtextdocument.h \
           ../src/goprplayer.h \
           ../src/goprpresentation.h \
           ../src/streams/goprimagestream.h
