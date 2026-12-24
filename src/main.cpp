#include <sailfishapp.h>

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickView>
#include <QScopedPointer>

#include "pricefeed.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    PriceFeed feed;   // outlives the view, which has it as a context property
    QScopedPointer<QQuickView> view(SailfishApp::createView());
    view->rootContext()->setContextProperty(QStringLiteral("feed"), &feed);
    view->setSource(SailfishApp::pathToMainQml());
    view->show();
    return app->exec();
}
