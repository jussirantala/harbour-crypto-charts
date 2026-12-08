#ifndef PRICEFEED_H
#define PRICEFEED_H

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "kraken.h"

class QNetworkAccessManager;
class QNetworkReply;
class QWebSocket;

// BTC/USD from Kraken's public API (no key).
//
//   active (app in foreground)  -> REST history once, then WebSocket v2: live candles + ticker
//   cover visible, app inactive -> WebSocket closed; REST poll of the app's interval and
//                                  candle count every 5 min into the same series the
//                                  chart shows
//   otherwise                   -> nothing (no socket, no polling)
class PriceFeed : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool coverVisible READ coverVisible WRITE setCoverVisible NOTIFY coverVisibleChanged)
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(int visibleCount READ visibleCount WRITE setVisibleCount NOTIFY candlesChanged)
    Q_PROPERTY(QVariantList candles READ candles NOTIFY candlesChanged)
    Q_PROPERTY(double price READ price NOTIFY priceChanged)
    Q_PROPERTY(double changePct READ changePct NOTIFY priceChanged)
    Q_PROPERTY(double high24 READ high24 NOTIFY priceChanged)
    Q_PROPERTY(double low24 READ low24 NOTIFY priceChanged)
    Q_PROPERTY(bool hasTicker READ hasTicker NOTIFY priceChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(double updated READ updated NOTIFY priceChanged)

public:
    explicit PriceFeed(QObject *parent = nullptr);
    ~PriceFeed() override;

    // Cover REST polling period: 5 minutes while the cover is visible and the app is
    // inactive. The poll fetches the app's interval and visibleCount (see pollSinceSecs).
    static const int PollMs = 5 * 60 * 1000;

    // Seconds-ago start for a REST OHLC request covering `candleCount` candles of
    // `intervalMinutes`, plus 5 candles of slack. Kraken's OHLC endpoint returns at
    // most 720 candles per request; visibleCount is bounded to 240 by setVisibleCount.
    static qint64 pollSinceSecs(int intervalMinutes, int candleCount, qint64 nowSecs) {
        return nowSecs - (qint64(candleCount) + 5) * intervalMinutes * 60;
    }

    bool active() const { return m_active; }
    void setActive(bool a);
    bool coverVisible() const { return m_coverVisible; }
    void setCoverVisible(bool v);
    int interval() const { return m_interval; }
    void setInterval(int minutes);
    int visibleCount() const { return m_visibleCount; }
    void setVisibleCount(int n);

    QVariantList candles() const { return m_series.toVariant(m_visibleCount); }
    double price() const { return m_price; }
    double changePct() const { return m_ticker.changePct; }
    double high24() const { return m_ticker.high; }
    double low24() const { return m_ticker.low; }
    bool hasTicker() const { return m_ticker.valid; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    double updated() const { return double(m_updated); }

    Q_INVOKABLE void refresh();

signals:
    void activeChanged();
    void coverVisibleChanged();
    void intervalChanged();
    void candlesChanged();
    void priceChanged();
    void statusChanged();

private:
    void updateMode();
    void setStatus(const QString &s, const QString &err = QString());

    void startLive();
    void stopLive();
    void loadHistory();
    void openSocket();
    void closeSocket();
    void scheduleReconnect();
    void onSocketMessage(const QString &msg);

    void poll();

    QNetworkReply *getOhlc(int interval, qint64 sinceSecs = 0);
    void setPrice(double p);
    void markCandlesDirty();

    QNetworkAccessManager *m_nam;
    QWebSocket *m_ws = nullptr;
    QTimer m_pollTimer;
    QTimer m_reconnectTimer;
    QTimer m_watchdog;
    QTimer m_emitTimer;

    bool m_active = false;
    bool m_coverVisible = false;
    bool m_live = false;
    int m_interval = 1;
    int m_visibleCount = 60;
    int m_generation = 0;          // bumped on every mode/interval change; stale replies are dropped
    int m_reconnectDelay = 2;
    qint64 m_lastPoll = 0;

    CandleSeries m_series{720};
    Ticker m_ticker;
    double m_price = 0;
    qint64 m_updated = 0;
    QString m_status;
    QString m_error;
};

#endif // PRICEFEED_H
