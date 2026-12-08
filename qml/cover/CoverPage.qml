import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"
import "../js/format.js" as F

// The same candles as the app's chart: the interval and count selected in the app,
// kept up to date by a REST poll every 5 min while this cover is visible and the
// app is in the background.
CoverBackground {
    id: cover

    readonly property var bars: feed.candles
    readonly property real change: F.seriesChange(bars)

    Binding {
        target: feed
        property: "coverVisible"
        value: cover.status === Cover.Active || cover.status === Cover.Activating
    }

    Column {
        id: top
        anchors { left: parent.left; right: parent.right; top: parent.top
                  topMargin: Theme.paddingLarge; leftMargin: Theme.paddingLarge; rightMargin: Theme.paddingLarge }

        Label {
            text: feed.pair
            font.pixelSize: Theme.fontSizeExtraSmall
            color: Theme.secondaryColor
        }
        Label {
            width: parent.width
            text: F.price(feed.price, feed.decimals)
            font.pixelSize: Theme.fontSizeLarge
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Theme.fontSizeSmall
            color: Theme.highlightColor
        }
        Label {
            text: isNaN(cover.change) ? " " : F.pct(cover.change) + "  " + F.spanLabel(feed.visibleCount * feed.interval)
            font.pixelSize: Theme.fontSizeExtraSmall
            color: isNaN(cover.change) ? Theme.secondaryColor : cover.change >= 0 ? "#26a69a" : "#ef5350"
        }
    }

    CandleChart {
        anchors { left: parent.left; right: parent.right; top: top.bottom; topMargin: Theme.paddingMedium }
        bars: cover.bars
        sideMargin: Theme.paddingLarge
        plotHeight: Math.max(Theme.itemSizeSmall,
                             cover.height - top.height - footer.height - Theme.paddingLarge * 2 - Theme.paddingMedium
                             - Theme.itemSizeSmall)
        showInfo: false
        showVolume: false
        showPriceAxis: false
        showTimeAxis: false
        interactive: false
    }

    Label {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  leftMargin: Theme.paddingLarge; rightMargin: Theme.paddingLarge
                  bottomMargin: Theme.itemSizeSmall + Theme.paddingSmall }
        text: feed.status === "offline" ? qsTr("Offline")
              : feed.updated > 0 ? Qt.formatTime(new Date(feed.updated), "hh:mm") : ""
        font.pixelSize: Theme.fontSizeTiny
        color: Theme.secondaryColor
        horizontalAlignment: Text.AlignRight
    }

    CoverActionList {
        CoverAction {
            iconSource: "image://theme/icon-cover-refresh"
            onTriggered: feed.refresh()
        }
    }
}
