#ifndef KRAKEN_H
#define KRAKEN_H

// Kraken public market data: parsing and candle bookkeeping. QtCore only, so the
// unit tests build without the GUI or network modules.

#include <QByteArray>
#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

struct Candle {
    qint64 t = 0;        // interval start, ms since epoch (UTC)
    double o = 0, h = 0, l = 0, c = 0, v = 0;
};

struct Ticker {
    double last = 0, high = 0, low = 0, changePct = 0;
    bool valid = false;
};

// A Kraken trading pair as the app needs it: REST name, WebSocket v2 symbol, price decimals.
struct PairInfo {
    QString rest;        // REST name (AssetPairs "altname"), e.g. "XBTUSD"
    QString symbol;      // WebSocket v2 symbol, also the display name, e.g. "BTC/USD"
    QString legacy;      // AssetPairs "wsname" (WebSocket v1 style), e.g. "XBT/USD"; searchable
    int decimals = 1;    // AssetPairs "pair_decimals"

    bool isValid() const { return !rest.isEmpty() && symbol.contains(QLatin1Char('/')); }
    QString base() const { return symbol.section(QLatin1Char('/'), 0, 0); }
    QString quote() const { return symbol.section(QLatin1Char('/'), 1); }
    bool operator==(const PairInfo &o) const { return symbol == o.symbol && rest == o.rest; }
    QVariantMap toVariant() const;
};

namespace Kraken {

// The pair used when nothing is stored: hard-coded, never needs the AssetPairs list.
PairInfo defaultPair();

// WebSocket v2 spells XBT as BTC and XDG as DOGE: "XRP/XBT" -> "XRP/BTC"
QString wsSymbol(const QString &wsname);

// GET https://api.kraken.com/0/public/AssetPairs -> online currency pairs with a wsname,
// without fiat/fiat pairs, sorted by symbol. Returns an empty list and sets *error on failure.
QVector<PairInfo> parseAssetPairs(const QByteArray &body, QString *error = nullptr);

// On-disk cache of the pair list: {"time": ms, "pairs": [{"r","s","l","d"}, ...]}
QByteArray pairsToJson(const QVector<PairInfo> &pairs, qint64 savedMs);
QVector<PairInfo> pairsFromJson(const QByteArray &body, qint64 *savedMs = nullptr);

// Selected pair in QSettings (group "pair"); the default when missing or malformed
PairInfo loadPair(QSettings &s);
void savePair(QSettings &s, const PairInfo &p);

// Kraken rejected the pair: REST error string / WebSocket v2 subscribe ack
bool isUnknownPairError(const QString &restError);
bool isUnsupportedPairAck(const QJsonObject &wsMessage);

// The pair list is refreshed when older than 24 h, and at most once per 5 min
const qint64 PairsMaxAgeMs = 24LL * 60 * 60 * 1000;
const qint64 PairsRefreshGapMs = 5LL * 60 * 1000;
bool pairsStale(qint64 savedMs, qint64 nowMs);
bool pairsRefreshAllowed(qint64 lastAttemptMs, qint64 nowMs);
// Milliseconds until a refresh is allowed again (0 = now), for a deferred re-check
qint64 pairsRefreshDelayMs(qint64 lastAttemptMs, qint64 nowMs);

// What a fresh pair list means for the selected pair
struct PairReconcile {
    enum Action { Keep, Update, Fallback };
    Action action = Keep;
    PairInfo pair;               // Update: the listed pair; Fallback: the default pair
    bool restChanged = false;    // Update: the REST name differs, so the chart must reload
};
// Keep when unchanged (or when the default pair is missing from the list: it is always usable),
// Update when listed with a new REST name or decimals, Fallback to the default pair when gone.
PairReconcile reconcilePair(const QVector<PairInfo> &list, const PairInfo &current);

// Both currencies are fiat (EUR/USD, USD/CAD...): not a crypto pair. `wsname` is "XBT/USD" style.
bool isFiatPair(const QString &wsname);

// REST  https://api.kraken.com/0/public/OHLC?pair=XBTUSD&interval=N
// result.<pair> = [[time(s), open, high, low, close, vwap, volume, count], ...] with numeric strings
QVector<Candle> parseRestOhlc(const QByteArray &body, QString *error = nullptr);

// "2026-12-04T23:31:00.000000000Z" -> ms since epoch, -1 on failure
qint64 parseIsoUtc(const QString &s);

// One element of a WebSocket v2 "ohlc" message's data array
Candle candleFromWs(const QJsonObject &o);

// One element of a WebSocket v2 "ticker" message's data array
Ticker tickerFromWs(const QJsonObject &o);

QByteArray subscribeMessage(const QString &channel, const QString &symbol, int interval = 0, bool snapshot = false);

} // namespace Kraken

// Time-ordered candles of one interval, at most `max` kept.
class CandleSeries
{
public:
    explicit CandleSeries(int max = 240) : m_max(max) {}

    void clear() { m_items.clear(); }
    void setAll(const QVector<Candle> &candles);
    // Insert or replace by start time. Returns false for candles older than the kept range.
    bool upsert(const Candle &c);

    const QVector<Candle> &items() const { return m_items; }
    bool isEmpty() const { return m_items.isEmpty(); }
    const Candle &last() const { return m_items.last(); }

    // The newest n candles (all when n < 0) as [{t, o, h, l, c, v}] for QML
    QVariantList toVariant(int n = -1) const;

private:
    void trim();
    int m_max;
    QVector<Candle> m_items;
};

#endif // KRAKEN_H
