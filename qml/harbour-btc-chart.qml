import QtQuick 2.0
import Sailfish.Silica 1.0
import "pages"

ApplicationWindow {
    id: app

    initialPage: Component { MainPage { } }
    cover: Qt.resolvedUrl("cover/CoverPage.qml")
    allowedOrientations: defaultAllowedOrientations

    // Foreground: live WebSocket feed. Background: the cover polls every 5 minutes.
    Binding {
        target: feed
        property: "active"
        value: Qt.application.active
    }
}
