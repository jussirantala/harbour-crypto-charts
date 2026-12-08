# Unit tests for the Kraken parsing, candle logic and cover polling constants
# (QtCore only: the cover tests use PriceFeed's static members only, so pricefeed.h
# is included from tst_kraken.cpp but not listed here -- listing it would make qmake
# moc it, and the moc object would need pricefeed.cpp's Network/WebSocket code).
#   cd tests && qmake && make && ./tst_kraken
TEMPLATE = app
TARGET = tst_kraken
QT = core testlib
CONFIG += console testcase c++11
CONFIG -= app_bundle
SOURCES += tst_kraken.cpp ../src/kraken.cpp
HEADERS += ../src/kraken.h
