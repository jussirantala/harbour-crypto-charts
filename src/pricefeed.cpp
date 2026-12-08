#include "pricefeed.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QWebSocket>

namespace {
const char *const RestOhlc = "https://api.kraken.com/0/public/OHLC";
const char *const RestAssetPairs = "https://api.kraken.com/0/public/AssetPairs";
const char *const WsUrl = "wss://ws.kraken.com/v2";
const int RequestTimeoutMs = 15 * 1000;
const int PairsTimeoutMs = 30 * 1000;     // the pair list is ~700 kB
const int WatchdogMs = 20 * 1000;      // Kraken sends a heartbeat every second while subscribed
const int EmitThrottleMs = 250;        // at most 4 chart repaints per second
const int BlockedPollMs = 60 * 1000;   // REST refresh while the WebSocket refuses the pair
#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif
const char *const UserAgent = "harbour-crypto-charts/" APP_VERSION " (Sailfish OS)";

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

bool isAllowedInterval(int minutes)
{
    static const int allowed[] = {1, 5, 15, 30, 60, 240, 1440};
    for (int a : allowed) if (a == minutes) return true;
    return false;
}

QString pairsCachePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/pairs.json");
}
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

    m_recheckTimer.setSingleShot(true);
    connect(&m_recheckTimer, &QTimer::timeout, this, [this]() {
        if (!m_pairsLoading) downloadPairs();
    });

    m_blockedPollTimer.setInterval(BlockedPollMs);
    connect(&m_blockedPollTimer, &QTimer::timeout, this, &PriceFeed::pollBlocked);

    m_emitTimer.setSingleShot(true);
    m_emitTimer.setInterval(EmitThrottleMs);
    connect(&m_emitTimer, &QTimer::timeout, this, [this]() {
        emit candlesChanged();
    });

    m_status = QStringLiteral("paused");

    // Defaults (BTC/USD, 1 min, 60 candles) apply with no settings; the stored pair carries its
    // own REST name and decimals, so start-up never waits for the pair list.
    m_pair = Kraken::loadPair(m_settings);
    const int storedInterval = m_settings.value(QStringLiteral("interval"), 1).toInt();
    if (isAllowedInterval(storedInterval)) m_interval = storedInterval;
    m_visibleCount = qBound(15, m_settings.value(QStringLiteral("visibleCount"), 60).toInt(), 240);

    loadPairsCache();
    checkPairs();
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
    if (a) checkPairs();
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
    if (!isAllowedInterval(minutes) || minutes == m_interval) return;
    m_interval = minutes;
    m_settings.setValue(QStringLiteral("interval"), minutes);
    m_series.clear();
    emit intervalChanged();
    emit candlesChanged();
    restart();
}

// Reload everything for a changed interval or pair
void PriceFeed::restart()
{
    if (m_live) {
        stopLive();
        startLive();
    } else if (m_coverVisible) {
        ++m_generation;    // drop in-flight replies for the old interval or pair
        poll();
    }
}

void PriceFeed::setVisibleCount(int n)
{
    n = qBound(15, n, 240);
    if (n == m_visibleCount) return;
    m_visibleCount = n;
    m_settings.setValue(QStringLiteral("visibleCount"), n);
    emit candlesChanged();
}

void PriceFeed::refresh()
{
    m_liveBlocked = false;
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
    m_liveBlocked = false;
    m_blockedPollTimer.stop();
    ++m_generation;
    m_reconnectDelay = 2;
    setStatus(QStringLiteral("connecting"));
    loadHistory();
}

void PriceFeed::stopLive()
{
    m_live = false;
    m_blockedPollTimer.stop();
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
                if (Kraken::isUnknownPairError(err)) {
                    onPairRejected(err);
                    return;
                }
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
        ws->sendTextMessage(QString::fromUtf8(Kraken::subscribeMessage(QStringLiteral("ohlc"), m_pair.symbol, m_interval, true)));
        ws->sendTextMessage(QString::fromUtf8(Kraken::subscribeMessage(QStringLiteral("ticker"), m_pair.symbol, 0, true)));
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
    if (!m_live || m_liveBlocked || m_reconnectTimer.isActive()) return;
    m_reconnectTimer.start(m_reconnectDelay * 1000);
    m_reconnectDelay = qMin(m_reconnectDelay * 2, 60);
}

void PriceFeed::onSocketMessage(const QString &msg)
{
    m_watchdog.start();
    const QJsonObject o = QJsonDocument::fromJson(msg.toUtf8()).object();
    if (Kraken::isUnsupportedPairAck(o)) {
        // no live feed for this pair (e.g. not on WebSocket v2): stop retrying, keep the REST candles
        m_liveBlocked = true;
        m_blockedPollTimer.start();
        m_watchdog.stop();
        closeSocket();
        onPairRejected(tr("Live updates are not available for this pair"));
        return;
    }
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
            if (Kraken::isUnknownPairError(err)) onPairRejected(err);
            else setStatus(QStringLiteral("offline"), err);
            return;
        }
        for (const Candle &c : candles) m_series.upsert(c);
        setPrice(candles.last().c);
        markCandlesDirty();
        setStatus(m_coverVisible ? QStringLiteral("polling") : QStringLiteral("paused"));
    });
}

// Live updates refused for this pair: refresh the candles over REST every minute while the app is
// in the foreground (stopLive and startLive stop the timer).
void PriceFeed::pollBlocked()
{
    if (!m_live || !m_liveBlocked) return;
    const int gen = m_generation;
    const qint64 since = pollSinceSecs(m_interval, m_visibleCount, nowMs() / 1000);
    QNetworkReply *reply = getOhlc(m_interval, since);
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_generation || !m_live || reply->error() != QNetworkReply::NoError) return;
        const QVector<Candle> candles = Kraken::parseRestOhlc(reply->readAll());
        if (candles.isEmpty()) return;
        for (const Candle &c : candles) m_series.upsert(c);
        setPrice(candles.last().c);
        markCandlesDirty();
    });
}

// ---- helpers ---------------------------------------------------------------

QNetworkReply *PriceFeed::getOhlc(int interval, qint64 sinceSecs)
{
    QUrl url(QString::fromLatin1(RestOhlc));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("pair"), m_pair.rest);
    q.addQueryItem(QStringLiteral("interval"), QString::number(interval));
    if (sinceSecs > 0) q.addQueryItem(QStringLiteral("since"), QString::number(sinceSecs));
    url.setQuery(q);
    return get(url, RequestTimeoutMs);
}

QNetworkReply *PriceFeed::get(const QUrl &url, int timeoutMs)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(UserAgent));
    QNetworkReply *reply = m_nam->get(req);
    QTimer::singleShot(timeoutMs, reply, [reply]() {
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

// ---- pairs -----------------------------------------------------------------

void PriceFeed::selectPair(const QString &symbol)
{
    if (symbol == m_pair.symbol) return;
    for (const PairInfo &p : m_pairs) {
        if (p.symbol == symbol) {
            applyPair(p);
            return;
        }
    }
    if (symbol == Kraken::defaultPair().symbol) applyPair(Kraken::defaultPair());
}

void PriceFeed::applyPair(const PairInfo &p)
{
    m_pair = p;
    Kraken::savePair(m_settings, m_pair);
    m_series.clear();
    m_ticker = Ticker();
    m_price = 0;
    m_updated = 0;
    emit pairChanged();
    emit candlesChanged();
    emit priceChanged();
    restart();
}

void PriceFeed::loadPairsCache()
{
    QFile f(pairsCachePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    m_pairs = Kraken::pairsFromJson(f.readAll(), &m_pairsSavedMs);
    m_pairsVariant.clear();
    for (const PairInfo &p : m_pairs) m_pairsVariant.append(p.toVariant());
}

// Downloads when the list is missing or older than 24 h; at most once per 5 min
void PriceFeed::checkPairs()
{
    if (m_pairsLoading) return;
    if (!Kraken::pairsStale(m_pairsSavedMs, nowMs())) return;
    if (!Kraken::pairsRefreshAllowed(m_pairsAttemptMs, nowMs())) return;
    downloadPairs();
}

void PriceFeed::downloadPairs()
{
    m_pairsAttemptMs = nowMs();
    m_pairsLoading = true;
    emit pairsLoadingChanged();
    QNetworkReply *reply = get(QUrl(QString::fromLatin1(RestAssetPairs)), PairsTimeoutMs);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_pairsLoading = false;
        emit pairsLoadingChanged();
        if (reply->error() != QNetworkReply::NoError) return;
        const QVector<PairInfo> pairs = Kraken::parseAssetPairs(reply->readAll());
        if (!pairs.isEmpty()) onPairsDownloaded(pairs);
    });
}

void PriceFeed::onPairsDownloaded(const QVector<PairInfo> &pairs)
{
    m_pairs = pairs;
    m_pairsSavedMs = nowMs();
    m_pairsVariant.clear();
    for (const PairInfo &p : m_pairs) m_pairsVariant.append(p.toVariant());

    const QString path = pairsCachePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(Kraken::pairsToJson(m_pairs, m_pairsSavedMs));
    emit pairsChanged();

    // the selected pair may have vanished or changed its REST name or decimals
    const Kraken::PairReconcile r = Kraken::reconcilePair(m_pairs, m_pair);
    if (r.action == Kraken::PairReconcile::Update) {
        m_pair = r.pair;
        Kraken::savePair(m_settings, m_pair);
        emit pairChanged();
        if (r.restChanged) restart();
    } else if (r.action == Kraken::PairReconcile::Fallback) {
        const QString gone = m_pair.symbol;
        applyPair(r.pair);
        setNotice(tr("%1 is no longer available. Showing %2.").arg(gone, r.pair.symbol));
    }
}

// Kraken refused the selected pair (REST unknown pair, WebSocket not supported): show why, and
// re-check the pair list; if the pair is gone from it, onPairsDownloaded falls back. Downloads
// are limited to once per 5 min: within that gap the re-check waits for the remaining time.
void PriceFeed::onPairRejected(const QString &reason)
{
    setStatus(QStringLiteral("offline"), reason);
    if (m_pairsLoading || m_recheckTimer.isActive()) return;
    const qint64 delay = Kraken::pairsRefreshDelayMs(m_pairsAttemptMs, nowMs());
    if (delay > 0) m_recheckTimer.start(int(delay));
    else downloadPairs();
}

void PriceFeed::setNotice(const QString &n)
{
    if (n == m_notice) return;
    m_notice = n;
    emit noticeChanged();
}

void PriceFeed::clearNotice()
{
    setNotice(QString());
}
