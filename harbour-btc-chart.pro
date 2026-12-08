TARGET = harbour-btc-chart

CONFIG += sailfishapp sailfishapp_i18n c++11
QT += network websockets

TRANSLATIONS += translations/$${TARGET}-fi.ts

SOURCES += src/main.cpp src/pricefeed.cpp src/kraken.cpp
HEADERS += src/pricefeed.h src/kraken.h

DISTFILES += qml/harbour-btc-chart.qml \
    qml/pages/*.qml \
    qml/cover/*.qml \
    qml/components/*.qml \
    qml/js/*.js \
    harbour-btc-chart.desktop \
    rpm/harbour-btc-chart.spec \
    translations/*.ts

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172
