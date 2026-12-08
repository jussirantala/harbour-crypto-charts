#include "pricefeed.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <QWebSocket>

namespace {
const char *const RestOhlc = "https://api.kraken.com/0/public/OHLC";
const char *const WsUrl = "wss://ws.kraken.com/v2";
const int RequestTimeoutMs = 15 * 1000;
const int WatchdogMs = 20 * 1000;      // Kraken sends a heartbeat every second while subscribed
const int EmitThrottleMs = 250;        // at most 4 chart repaints per second
const char *const UserAgent = "harbour-crypto-charts/0.2 (Sailfish OS)";

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
} // namespace

PriceFeed::PriceFeed(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    m_pollTimer.setInterval(PollMs);
    connect(&m_pollTimer, &QTimer::timeout, this, &PriceFeed::poll);

    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (m_live) openSocket();
    });

    m_watchdog.setSingleShot(true);
    m_watchdog.setInterval(WatchdogMs);
    connect(&m_watchdog, &QTimer::timeout, this, [this]() {
        if (!m_live) return;
        setStatus(QStringLiteral("reconnecting"), tr("No data from Kraken"));
        closeSocket();
        scheduleReconnect();
    });

    m_emitTimer.setSingleShot(true);
    m_emitTimer.setInterval(EmitThrottleMs);
    connect(&m_emitTimer, &QTimer::timeout, this, [this]() {
        emit candlesChanged();
    });

    m_status = QStringLiteral("paused");
}

PriceFeed::~PriceFeed()
{
    closeSocket();
}

// ---- properties -----------------------------------------------------------

void PriceFeed::setActive(bool a)
{
    if (a == m_active) return;
    m_active = a;
    emit activeChanged();
    updateMode();
}

void PriceFeed::setCoverVisible(bool v)
{
    if (v == m_coverVisible) return;
    m_coverVisible = v;
    emit coverVisibleChanged();
    updateMode();
}

void PriceFeed::setInterval(int minutes)
{
    static const int allowed[] = {1, 5, 15, 30, 60, 240, 1440};
    bool ok = false;
    for (int a : allowed) ok = ok || a == minutes;
    if (!ok || minutes == m_interval) return;
    m_interval = minutes;
    m_series.clear();
    emit intervalChanged();
    emit candlesChanged();
    if (m_live) {
        stopLive();
        startLive();
    } else if (m_coverVisible) {
        ++m_generation;    // drop in-flight replies for the old interval
        poll();
    }
}

void PriceFeed::setVisibleCount(int n)
{
    n = qBound(15, n, 240);
    if (n == m_visibleCount) return;
    m_visibleCount = n;
    emit candlesChanged();
}

void PriceFeed::refresh()
{
    if (m_active) {
        stopLive();
        startLive();
    } else {
        poll();
    }
}

// ---- mode -----------------------------------------------------------------

void PriceFeed::updateMode()
{
    if (m_active) {
        m_pollTimer.stop();
        if (!m_live) startLive();
        return;
    }
    if (m_live) stopLive();
    if (m_coverVisible) {
        if (!m_pollTimer.isActive()) m_pollTimer.start();
        if (nowMs() - m_lastPoll >= PollMs - 5000) poll();
        else setStatus(QStringLiteral("polling"));
    } else {
        m_pollTimer.stop();
        setStatus(QStringLiteral("paused"));
    }
}

void PriceFeed::setStatus(const QString &s, const QString &err)
{
    if (s == m_status && err == m_error) return;
    m_status = s;
    m_error = err;
    emit statusChanged();
}

// ---- live: REST history + WebSocket ----------------------------------------

void PriceFeed::startLive()
{
    m_live = true;
    ++m_generation;
    m_reconnectDelay = 2;
    setStatus(QStringLiteral("connecting"));
    loadHistory();
}

void PriceFeed::stopLive()
{
    m_live = false;
    ++m_generation;
    m_reconnectTimer.stop();
    m_watchdog.stop();
    closeSocket();
}

void PriceFeed::loadHistory()
{
    const int gen = m_generation;
    const int interval = m_interval;
    QNetworkReply *reply = getOhlc(interval);
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_generation || !m_live) return;
        if (reply->error() == QNetworkReply::NoError) {
            QString err;
            const QVector<Candle> candles = Kraken::parseRestOhlc(reply->readAll(), &err);
            if (!candles.isEmpty()) {
                m_series.setAll(candles);
                if (!m_ticker.valid) setPrice(candles.last().c);
                markCandlesDirty();
            } else {
                m_error = err;
            }
        } else {
            m_error = reply->errorString();
        }
        openSocket();     // even without history: the socket snapshot fills in recent candles
    });
}

void PriceFeed::openSocket()
{
    closeSocket();
    m_ws = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    QWebSocket *ws = m_ws;

    connect(ws, &QWebSocket::connected, this, [this, ws]() {
        if (ws != m_ws) return;
        ws->sendTextMessage(QString::fromUtf8(Kraken::subscribeMessage(QStringLiteral("ohlc"), m_interval, true)));
        ws->sendTextMessage(QString::fromUtf8(Kraken::subscribeMessage(QStringLiteral("ticker"), 0, true)));
        m_watchdog.start();
    });
    connect(ws, &QWebSocket::textMessageReceived, this, [this, ws](const QString &msg) {
        if (ws == m_ws) onSocketMessage(msg);
    });
    connect(ws, &QWebSocket::disconnected, this, [this, ws]() {
        if (ws != m_ws || !m_live) return;
        setStatus(QStringLiteral("reconnecting"), ws->errorString());
        scheduleReconnect();
    });
    connect(ws, static_cast<void (QWebSocket::*)(QAbstractSocket::SocketError)>(&QWebSocket::error),
            this, [this, ws](QAbstractSocket::SocketError) {
        if (ws != m_ws || !m_live) return;
        setStatus(QStringLiteral("reconnecting"), ws->errorString());
    });

    // Qt WebSockets on the device is 5.5: no open(QNetworkRequest), so no custom headers
    ws->open(QUrl(QString::fromLatin1(WsUrl)));
    m_watchdog.start();    // also covers a connect that never completes
}

void PriceFeed::closeSocket()
{
    if (!m_ws) return;
    QWebSocket *ws = m_ws;
    m_ws = nullptr;
    ws->disconnect(this);
    ws->abort();
    ws->deleteLater();
}

void PriceFeed::scheduleReconnect()
{
    if (!m_live || m_reconnectTimer.isActive()) return;
    m_reconnectTimer.start(m_reconnectDelay * 1000);
    m_reconnectDelay = qMin(m_reconnectDelay * 2, 60);
}

void PriceFeed::onSocketMessage(const QString &msg)
{
    m_watchdog.start();
    const QJsonObject o = QJsonDocument::fromJson(msg.toUtf8()).object();
    const QString channel = o.value(QStringLiteral("channel")).toString();
    if (channel == QLatin1String("heartbeat") || channel == QLatin1String("status")) {
        if (m_status != QLatin1String("live")) {
            m_reconnectDelay = 2;
            setStatus(QStringLiteral("live"));
        }
        return;
    }
    const QJsonArray data = o.value(QStringLiteral("data")).toArray();
    if (channel == QLatin1String("ohlc")) {
        bool changed = false;
        for (const QJsonValue &v : data) {
            const QJsonObject d = v.toObject();
            if (d.value(QStringLiteral("interval")).toInt() != m_interval) continue;
            const Candle c = Kraken::candleFromWs(d);
            changed = m_series.upsert(c) || changed;
            setPrice(c.c);
        }
        if (changed) markCandlesDirty();
        setStatus(QStringLiteral("live"));
    } else if (channel == QLatin1String("ticker") && !data.isEmpty()) {
        const Ticker t = Kraken::tickerFromWs(data.first().toObject());
        if (t.valid) {
            m_ticker = t;
            setPrice(t.last);
        }
        setStatus(QStringLiteral("live"));
    }
}

// ---- cover: REST polling ---------------------------------------------------

// Fetches the app's interval and candle count over REST into m_series, the same data
// the cover and the chart show. Runs on m_pollTimer while the cover is visible and the
// app is inactive; refresh() calls it directly for an immediate fetch.
void PriceFeed::poll()
{
    if (m_active) return;
    m_lastPoll = nowMs();
    const int gen = m_generation;
    const int interval = m_interval;
    const qint64 since = pollSinceSecs(interval, m_visibleCount, nowMs() / 1000);
    QNetworkReply *reply = getOhlc(interval, since);
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_generation || m_active) return;
        if (reply->error() != QNetworkReply::NoError) {
            setStatus(QStringLiteral("offline"), reply->errorString());
            return;
        }
        QString err;
        const QVector<Candle> candles = Kraken::parseRestOhlc(reply->readAll(), &err);
        if (candles.isEmpty()) {
            setStatus(QStringLiteral("offline"), err);
            return;
        }
        for (const Candle &c : candles) m_series.upsert(c);
        setPrice(candles.last().c);
        markCandlesDirty();
        setStatus(m_coverVisible ? QStringLiteral("polling") : QStringLiteral("paused"));
    });
}

// ---- helpers ---------------------------------------------------------------

QNetworkReply *PriceFeed::getOhlc(int interval, qint64 sinceSecs)
{
    QUrl url(QString::fromLatin1(RestOhlc));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("pair"), QStringLiteral("XBTUSD"));
    q.addQueryItem(QStringLiteral("interval"), QString::number(interval));
    if (sinceSecs > 0) q.addQueryItem(QStringLiteral("since"), QString::number(sinceSecs));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(UserAgent));
    QNetworkReply *reply = m_nam->get(req);
    QTimer::singleShot(RequestTimeoutMs, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    return reply;
}

void PriceFeed::setPrice(double p)
{
    if (p <= 0) return;
    m_price = p;
    m_updated = nowMs();
    emit priceChanged();
}

void PriceFeed::markCandlesDirty()
{
    if (!m_emitTimer.isActive()) m_emitTimer.start();
}
