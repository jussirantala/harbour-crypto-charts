import QtQuick 2.0
import Sailfish.Silica 1.0
import "../js/pairs.js" as P

// Pick the trading pair: search by base, quote or "BASE/QUOTE" (also Kraken's older
// names, e.g. XBT for BTC), narrowed by quote currency.
Page {
    id: page

    allowedOrientations: Orientation.All

    property string query: ""
    property string quote: ""        // "" = all quote currencies
    // feed.pairs is converted to JavaScript on every read: read it once per change
    property var allPairs: feed.pairs
    // the pair list is empty until the first download: still offer the default pair
    readonly property var listedPairs: allPairs.length > 0 ? allPairs
        : [{ symbol: "BTC/USD", base: "BTC", quote: "USD", legacy: "XBT/USD", decimals: 1 }]
    readonly property bool searchable: allPairs.length > 30
    readonly property var quotes: [""].concat(P.topQuotes(allPairs, 8))
    readonly property var results: P.filterPairs(listedPairs, query, quote)

    Component.onCompleted: feed.checkPairs()

    // The controls live outside the list: a SearchField in a ListView header loses
    // focus (and the keyboard closes) whenever the results model is replaced.
    Column {
        id: controls
        width: parent.width

        PageHeader {
            title: qsTr("Select pair")
        }

        SearchField {
            width: parent.width
            visible: page.searchable
            placeholderText: qsTr("Search pairs")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            EnterKey.iconSource: "image://theme/icon-m-enter-close"
            EnterKey.onClicked: focus = false
            onTextChanged: page.query = text
        }

        SilicaFlickable {
            width: parent.width
            height: page.searchable ? Theme.itemSizeSmall : 0
            visible: page.searchable
            contentWidth: quoteRow.width + 2 * Theme.horizontalPageMargin
            flickableDirection: Flickable.HorizontalFlick
            clip: true

            Row {
                id: quoteRow
                x: Theme.horizontalPageMargin - Theme.paddingMedium
                Repeater {
                    model: page.quotes
                    BackgroundItem {
                        width: quoteLabel.width + 2 * Theme.paddingLarge
                        height: Theme.itemSizeSmall
                        highlighted: down || page.quote === modelData
                        onClicked: page.quote = modelData
                        Label {
                            id: quoteLabel
                            anchors.centerIn: parent
                            text: modelData === "" ? qsTr("All") : modelData
                            font.pixelSize: Theme.fontSizeSmall
                            color: page.quote === modelData ? Theme.highlightColor : Theme.primaryColor
                        }
                    }
                }
            }
        }
    }

    SilicaListView {
        id: list
        anchors { top: controls.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        clip: true
        model: page.results
        currentIndex: -1

        delegate: BackgroundItem {
            readonly property bool current: modelData.symbol === feed.pair
            width: list.width
            height: Theme.itemSizeSmall
            highlighted: down || current
            onClicked: {
                feed.selectPair(modelData.symbol)
                pageStack.pop()
            }
            Label {
                anchors { left: parent.left; leftMargin: Theme.horizontalPageMargin
                          verticalCenter: parent.verticalCenter }
                text: modelData.symbol
                color: current ? Theme.highlightColor : Theme.primaryColor
            }
        }

        ViewPlaceholder {
            enabled: list.count === 0
            text: feed.pairsLoading && page.allPairs.length === 0 ? qsTr("Loading pairs…") : qsTr("No pairs found")
        }

        VerticalScrollDecorator { }
    }
}
