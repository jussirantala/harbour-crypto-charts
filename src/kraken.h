#ifndef KRAKEN_H
#define KRAKEN_H

// Kraken public market data: parsing and candle bookkeeping. QtCore only, so the
// unit tests build without the GUI or network modules.

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVector>

struct Candle {
    qint64 t = 0;        // interval start, ms since epoch (UTC)
    double o = 0, h = 0, l = 0, c = 0, v = 0;
};

struct Ticker {
    double last = 0, high = 0, low = 0, changePct = 0;
    bool valid = false;
};

namespace Kraken {

// REST  https://api.kraken.com/0/public/OHLC?pair=XBTUSD&interval=N
// result.<pair> = [[time(s), open, high, low, close, vwap, volume, count], ...] with numeric strings
QVector<Candle> parseRestOhlc(const QByteArray &body, QString *error = nullptr);

// "2026-12-04T23:31:00.000000000Z" -> ms since epoch, -1 on failure
qint64 parseIsoUtc(const QString &s);

// One element of a WebSocket v2 "ohlc" message's data array
Candle candleFromWs(const QJsonObject &o);

// One element of a WebSocket v2 "ticker" message's data array
Ticker tickerFromWs(const QJsonObject &o);

QByteArray subscribeMessage(const QString &channel, int interval = 0, bool snapshot = false);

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
