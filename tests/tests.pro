# Unit tests for the Kraken parsing and candle logic (QtCore only).
#   cd tests && qmake && make && ./tst_kraken
TEMPLATE = app
TARGET = tst_kraken
QT = core testlib
CONFIG += console testcase c++11
CONFIG -= app_bundle
SOURCES += tst_kraken.cpp ../src/kraken.cpp
HEADERS += ../src/kraken.h
