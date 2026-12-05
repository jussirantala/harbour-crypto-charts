#include <sailfishapp.h>

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickView>
#include <QScopedPointer>

#include "pricefeed.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    QScopedPointer<QQuickView> view(SailfishApp::createView());
    PriceFeed feed;
    view->rootContext()->setContextProperty(QStringLiteral("feed"), &feed);
    view->setSource(SailfishApp::pathToMainQml());
    view->show();
    return app->exec();
}
