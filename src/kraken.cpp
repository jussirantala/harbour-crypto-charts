#include "kraken.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QVariantMap>

#include <algorithm>

namespace {

double num(const QJsonValue &v)
{
    // REST sends numbers as strings, WebSocket v2 as JSON numbers
    return v.isString() ? v.toString().toDouble() : v.toDouble();
}

} // namespace

namespace Kraken {

QVector<Candle> parseRestOhlc(const QByteArray &body, QString *error)
{
    QVector<Candle> out;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("bad JSON");
        return out;
    }
    const QJsonObject root = doc.object();
    const QJsonArray errs = root.value(QStringLiteral("error")).toArray();
    if (!errs.isEmpty()) {
        if (error) *error = errs.first().toString();
        return out;
    }
    const QJsonObject result = root.value(QStringLiteral("result")).toObject();
    QJsonArray rows;
    for (auto it = result.begin(); it != result.end(); ++it) {
        if (it.key() != QLatin1String("last") && it.value().isArray()) {
            rows = it.value().toArray();
            break;
        }
    }
    out.reserve(rows.size());
    for (const QJsonValue &rv : rows) {
        const QJsonArray r = rv.toArray();
        if (r.size() < 7) continue;
        Candle c;
        c.t = qint64(num(r.at(0))) * 1000;
        c.o = num(r.at(1));
        c.h = num(r.at(2));
        c.l = num(r.at(3));
        c.c = num(r.at(4));
        c.v = num(r.at(6));
        if (c.t > 0 && c.h > 0) out.append(c);
    }
    std::sort(out.begin(), out.end(), [](const Candle &a, const Candle &b) { return a.t < b.t; });
    if (out.isEmpty() && error) *error = QStringLiteral("no candles");
    return out;
}

qint64 parseIsoUtc(const QString &s)
{
    if (s.size() < 19) return -1;
    QDateTime dt = QDateTime::fromString(s.left(19), Qt::ISODate);
    if (!dt.isValid()) return -1;
    dt.setTimeSpec(Qt::UTC);
    return dt.toMSecsSinceEpoch();
}

Candle candleFromWs(const QJsonObject &o)
{
    Candle c;
    c.t = parseIsoUtc(o.value(QStringLiteral("interval_begin")).toString());
    c.o = num(o.value(QStringLiteral("open")));
    c.h = num(o.value(QStringLiteral("high")));
    c.l = num(o.value(QStringLiteral("low")));
    c.c = num(o.value(QStringLiteral("close")));
    c.v = num(o.value(QStringLiteral("volume")));
    return c;
}

Ticker tickerFromWs(const QJsonObject &o)
{
    Ticker t;
    t.last = num(o.value(QStringLiteral("last")));
    t.high = num(o.value(QStringLiteral("high")));
    t.low = num(o.value(QStringLiteral("low")));
    t.changePct = num(o.value(QStringLiteral("change_pct")));
    t.valid = t.last > 0;
    return t;
}

QByteArray subscribeMessage(const QString &channel, int interval, bool snapshot)
{
    QJsonObject params;
    params.insert(QStringLiteral("channel"), channel);
    params.insert(QStringLiteral("symbol"), QJsonArray{QStringLiteral("BTC/USD")});
    params.insert(QStringLiteral("snapshot"), snapshot);
    if (interval > 0) params.insert(QStringLiteral("interval"), interval);
    QJsonObject msg;
    msg.insert(QStringLiteral("method"), QStringLiteral("subscribe"));
    msg.insert(QStringLiteral("params"), params);
    return QJsonDocument(msg).toJson(QJsonDocument::Compact);
}

} // namespace Kraken

void CandleSeries::setAll(const QVector<Candle> &candles)
{
    m_items = candles;
    trim();
}

bool CandleSeries::upsert(const Candle &c)
{
    if (c.t <= 0) return false;
    if (m_items.isEmpty() || c.t > m_items.last().t) {
        m_items.append(c);
        trim();
        return true;
    }
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].t == c.t) {
            m_items[i] = c;
            return true;
        }
        if (m_items[i].t < c.t) {           // a gap: keep the order
            m_items.insert(i + 1, c);
            trim();
            return true;
        }
    }
    return false;                           // older than everything kept
}

QVariantList CandleSeries::toVariant(int n) const
{
    const int start = (n < 0 || n >= m_items.size()) ? 0 : m_items.size() - n;
    QVariantList out;
    out.reserve(m_items.size() - start);
    for (int i = start; i < m_items.size(); ++i) {
        const Candle &c = m_items[i];
        QVariantMap m;
        m.insert(QStringLiteral("t"), double(c.t));
        m.insert(QStringLiteral("o"), c.o);
        m.insert(QStringLiteral("h"), c.h);
        m.insert(QStringLiteral("l"), c.l);
        m.insert(QStringLiteral("c"), c.c);
        m.insert(QStringLiteral("v"), c.v);
        out.append(m);
    }
    return out;
}

void CandleSeries::trim()
{
    if (m_items.size() > m_max)
        m_items.remove(0, m_items.size() - m_max);
}
