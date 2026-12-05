TARGET = harbour-btcfish

CONFIG += sailfishapp c++11
QT += network websockets

SOURCES += src/main.cpp src/pricefeed.cpp src/kraken.cpp
HEADERS += src/pricefeed.h src/kraken.h

DISTFILES += qml/harbour-btcfish.qml \
    qml/pages/*.qml \
    qml/cover/*.qml \
    qml/components/*.qml \
    qml/js/*.js \
    harbour-btcfish.desktop \
    rpm/harbour-btcfish.spec

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172
