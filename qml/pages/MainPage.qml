import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"
import "../js/format.js" as F

Page {
    id: page

    allowedOrientations: Orientation.All

    readonly property var intervals: [1, 5, 15, 60, 240, 1440]
    readonly property bool up: feed.hasTicker ? feed.changePct >= 0 : F.seriesChange(feed.candles) >= 0

    function statusText() {
        switch (feed.status) {
        case "live": return qsTr("Live")
        case "connecting": return qsTr("Connecting…")
        case "reconnecting": return qsTr("Reconnecting…")
        case "offline": return qsTr("Offline")
        default: return qsTr("Paused")
        }
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                text: qsTr("Reload")
                onClicked: feed.refresh()
            }
            MenuItem {
                text: qsTr("Select pair")
                onClicked: pageStack.push(Qt.resolvedUrl("PairPage.qml"))
            }
        }

        Column {
            id: column
            width: parent.width
            spacing: Theme.paddingSmall

            PageHeader {
                title: feed.pair
                description: "Kraken"

                MouseArea {
                    anchors.fill: parent
                    onClicked: pageStack.push(Qt.resolvedUrl("PairPage.qml"))
                }
            }

            // shown when the selected pair disappeared from Kraken and BTC/USD was restored
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: feed.notice !== ""
                text: feed.notice
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.highlightColor
                wrapMode: Text.Wrap
                Timer {
                    running: feed.notice !== "" && Qt.application.active
                    interval: 10000
                    onTriggered: feed.clearNotice()
                }
            }

            // price + 24 h change
            Item {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                height: priceLabel.height

                Label {
                    id: priceLabel
                    text: F.price(feed.price, feed.decimals)
                    font.pixelSize: Theme.fontSizeHuge
                    color: Theme.highlightColor
                }
                Column {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    Label {
                        anchors.right: parent.right
                        text: feed.hasTicker ? F.pct(feed.changePct) : ""
                        font.pixelSize: Theme.fontSizeLarge
                        color: page.up ? "#26a69a" : "#ef5350"
                    }
                    Label {
                        anchors.right: parent.right
                        text: feed.hasTicker ? qsTr("24 h") : ""
                        font.pixelSize: Theme.fontSizeExtraSmall
                        color: Theme.secondaryColor
                    }
                }
            }

            // status + 24 h range
            Item {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                height: statusRow.height

                Row {
                    id: statusRow
                    spacing: Theme.paddingSmall
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.paddingMedium; height: width; radius: width / 2
                        color: feed.status === "live" ? "#26a69a"
                             : feed.status === "offline" ? "#ef5350" : "#ffb300"
                    }
                    Label {
                        text: page.statusText()
                        font.pixelSize: Theme.fontSizeExtraSmall
                        color: Theme.secondaryColor
                    }
                }
                Label {
                    anchors.right: parent.right
                    width: Math.min(implicitWidth, parent.width - statusRow.width - Theme.paddingMedium)
                    horizontalAlignment: Text.AlignRight
                    truncationMode: TruncationMode.Fade
                    visible: feed.hasTicker
                    text: qsTr("L %1  H %2").arg(F.price(feed.low24, feed.decimals)).arg(F.price(feed.high24, feed.decimals))
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: Theme.secondaryColor
                }
            }

            // interval selector
            Row {
                x: Theme.horizontalPageMargin - Theme.paddingSmall
                width: parent.width - 2 * Theme.horizontalPageMargin + 2 * Theme.paddingSmall
                Repeater {
                    model: page.intervals
                    BackgroundItem {
                        width: parent.width / page.intervals.length
                        height: Theme.itemSizeSmall
                        highlighted: down || feed.interval === modelData
                        onClicked: feed.interval = modelData
                        Label {
                            anchors.centerIn: parent
                            text: F.intervalLabel(modelData)
                            font.pixelSize: Theme.fontSizeSmall
                            color: feed.interval === modelData ? Theme.highlightColor : Theme.primaryColor
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: chart.height

                CandleChart {
                    id: chart
                    width: parent.width
                    bars: feed.candles
                    decimals: feed.decimals
                    timeFormat: feed.interval >= 1440 ? "d.M." : feed.interval >= 240 ? "d.M. hh:mm" : "hh:mm"
                    plotHeight: page.isPortrait ? page.height * 0.42 : page.height * 0.5
                }
                BusyIndicator {
                    anchors.centerIn: parent
                    size: BusyIndicatorSize.Medium
                    running: feed.candles.length === 0 && feed.status !== "offline"
                }
            }

            Slider {
                width: parent.width
                minimumValue: 15
                maximumValue: 240
                stepSize: 5
                value: feed.visibleCount
                label: qsTr("Candles shown")
                valueText: value
                onValueChanged: feed.visibleCount = value
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: feed.error !== "" && feed.status !== "live"
                text: feed.error
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                wrapMode: Text.Wrap
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                text: qsTr("Market data from Kraken's public API. Not affiliated with Kraken. Not financial advice.")
                font.pixelSize: Theme.fontSizeTiny
                color: Theme.secondaryColor
                wrapMode: Text.Wrap
            }
        }

        VerticalScrollDecorator { }
    }
}
