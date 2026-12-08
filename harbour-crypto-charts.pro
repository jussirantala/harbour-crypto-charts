TARGET = harbour-crypto-charts

CONFIG += sailfishapp sailfishapp_i18n c++11
QT += network websockets

# the version comes from the spec, for the User-Agent
APP_VERSION = $$system(sed -n 's/^Version:[[:space:]]*//p' $$PWD/rpm/harbour-crypto-charts.spec)
!isEmpty(APP_VERSION): DEFINES += APP_VERSION=\\\"$$APP_VERSION\\\"

TRANSLATIONS += translations/$${TARGET}-fi.ts

SOURCES += src/main.cpp src/pricefeed.cpp src/kraken.cpp
HEADERS += src/pricefeed.h src/kraken.h

DISTFILES += qml/harbour-crypto-charts.qml \
    qml/pages/*.qml \
    qml/cover/*.qml \
    qml/components/*.qml \
    qml/js/*.js \
    harbour-crypto-charts.desktop \
    rpm/harbour-crypto-charts.spec \
    translations/*.ts

SAILFISHAPP_ICONS = 86x86 108x108 128x128 172x172
