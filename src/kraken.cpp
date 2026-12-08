#include "kraken.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QStringList>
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

QByteArray subscribeMessage(const QString &channel, const QString &symbol, int interval, bool snapshot)
{
    QJsonObject params;
    params.insert(QStringLiteral("channel"), channel);
    params.insert(QStringLiteral("symbol"), QJsonArray{symbol});
    params.insert(QStringLiteral("snapshot"), snapshot);
    if (interval > 0) params.insert(QStringLiteral("interval"), interval);
    QJsonObject msg;
    msg.insert(QStringLiteral("method"), QStringLiteral("subscribe"));
    msg.insert(QStringLiteral("params"), params);
    return QJsonDocument(msg).toJson(QJsonDocument::Compact);
}

PairInfo defaultPair()
{
    PairInfo p;
    p.rest = QStringLiteral("XBTUSD");
    p.symbol = QStringLiteral("BTC/USD");
    p.legacy = QStringLiteral("XBT/USD");
    p.decimals = 1;
    return p;
}

QString wsSymbol(const QString &wsname)
{
    QStringList parts = wsname.split(QLatin1Char('/'));
    for (QString &part : parts) {
        if (part == QLatin1String("XBT")) part = QStringLiteral("BTC");
        else if (part == QLatin1String("XDG")) part = QStringLiteral("DOGE");
    }
    return parts.join(QLatin1Char('/'));
}

QVector<PairInfo> parseAssetPairs(const QByteArray &body, QString *error)
{
    QVector<PairInfo> out;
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
    QSet<QString> seen;
    for (auto it = result.begin(); it != result.end(); ++it) {
        const QJsonObject e = it.value().toObject();
        if (e.value(QStringLiteral("status")).toString() != QLatin1String("online")) continue;
        // only currency/crypto pairs: other asset classes are not on WebSocket v2
        const QJsonValue ab = e.value(QStringLiteral("aclass_base"));
        const QJsonValue aq = e.value(QStringLiteral("aclass_quote"));
        if ((!ab.isUndefined() && ab.toString() != QLatin1String("currency"))
            || (!aq.isUndefined() && aq.toString() != QLatin1String("currency")))
            continue;
        PairInfo p;
        p.legacy = e.value(QStringLiteral("wsname")).toString();
        p.rest = e.value(QStringLiteral("altname")).toString();
        if (p.rest.isEmpty() || p.legacy.count(QLatin1Char('/')) != 1) continue;
        if (isFiatPair(p.legacy)) continue;
        p.symbol = wsSymbol(p.legacy);
        p.decimals = qBound(0, e.value(QStringLiteral("pair_decimals")).toInt(2), 12);
        if (seen.contains(p.symbol)) continue;
        seen.insert(p.symbol);
        out.append(p);
    }
    std::sort(out.begin(), out.end(), [](const PairInfo &a, const PairInfo &b) { return a.symbol < b.symbol; });
    if (out.isEmpty() && error) *error = QStringLiteral("no pairs");
    return out;
}

QByteArray pairsToJson(const QVector<PairInfo> &pairs, qint64 savedMs)
{
    QJsonArray arr;
    for (const PairInfo &p : pairs) {
        QJsonObject o;
        o.insert(QStringLiteral("r"), p.rest);
        o.insert(QStringLiteral("s"), p.symbol);
        o.insert(QStringLiteral("l"), p.legacy);
        o.insert(QStringLiteral("d"), p.decimals);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("time"), double(savedMs));
    root.insert(QStringLiteral("pairs"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QVector<PairInfo> pairsFromJson(const QByteArray &body, qint64 *savedMs)
{
    QVector<PairInfo> out;
    if (savedMs) *savedMs = 0;
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonArray arr = root.value(QStringLiteral("pairs")).toArray();
    out.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        PairInfo p;
        p.rest = o.value(QStringLiteral("r")).toString();
        p.symbol = o.value(QStringLiteral("s")).toString();
        p.legacy = o.value(QStringLiteral("l")).toString();
        p.decimals = qBound(0, o.value(QStringLiteral("d")).toInt(2), 12);
        if (p.isValid()) out.append(p);
    }
    if (savedMs && !out.isEmpty()) *savedMs = qint64(root.value(QStringLiteral("time")).toDouble());
    return out;
}

PairInfo loadPair(QSettings &s)
{
    PairInfo p;
    p.rest = s.value(QStringLiteral("pair/rest")).toString();
    p.symbol = s.value(QStringLiteral("pair/symbol")).toString();
    p.legacy = s.value(QStringLiteral("pair/legacy")).toString();
    p.decimals = qBound(0, s.value(QStringLiteral("pair/decimals"), 1).toInt(), 12);
    return p.isValid() ? p : defaultPair();
}

void savePair(QSettings &s, const PairInfo &p)
{
    s.setValue(QStringLiteral("pair/rest"), p.rest);
    s.setValue(QStringLiteral("pair/symbol"), p.symbol);
    s.setValue(QStringLiteral("pair/legacy"), p.legacy);
    s.setValue(QStringLiteral("pair/decimals"), p.decimals);
}

bool isUnknownPairError(const QString &restError)
{
    return restError.contains(QLatin1String("Unknown asset pair"), Qt::CaseInsensitive);
}

bool isUnsupportedPairAck(const QJsonObject &m)
{
    return m.value(QStringLiteral("method")).toString() == QLatin1String("subscribe")
        && m.contains(QStringLiteral("success")) && !m.value(QStringLiteral("success")).toBool(true)
        && m.value(QStringLiteral("error")).toString().contains(QLatin1String("Currency pair not supported"),
                                                                Qt::CaseInsensitive);
}

bool isFiatPair(const QString &wsname)
{
    // AssetPairs has no fiat flag, and the Z prefix is unreliable (ZRX, ZK and ZRO are crypto),
    // so compare against a fixed list of the fiat currencies Kraken offers.
    static const QSet<QString> fiat = {
        QStringLiteral("USD"), QStringLiteral("EUR"), QStringLiteral("GBP"), QStringLiteral("JPY"),
        QStringLiteral("CAD"), QStringLiteral("CHF"), QStringLiteral("AUD"), QStringLiteral("AED"),
        QStringLiteral("ARS"), QStringLiteral("CLP"), QStringLiteral("COP"), QStringLiteral("DKK"),
        QStringLiteral("GEL"), QStringLiteral("GHS"), QStringLiteral("LKR"), QStringLiteral("MXN"),
        QStringLiteral("PLN"), QStringLiteral("SEK"), QStringLiteral("UGX"), QStringLiteral("VND"),
        QStringLiteral("XOF")};
    const QStringList parts = wsname.split(QLatin1Char('/'));
    if (parts.size() != 2) return false;
    for (QString part : parts) {
        // legacy four-letter names: ZUSD, ZEUR
        if (part.size() == 4 && part.startsWith(QLatin1Char('Z'))) part.remove(0, 1);
        if (!fiat.contains(part)) return false;
    }
    return true;
}

PairReconcile reconcilePair(const QVector<PairInfo> &list, const PairInfo &current)
{
    PairReconcile r;
    for (const PairInfo &p : list) {
        if (p.symbol != current.symbol) continue;
        if (p.rest != current.rest || p.decimals != current.decimals) {
            r.action = PairReconcile::Update;
            r.pair = p;
            r.restChanged = p.rest != current.rest;
        }
        return r;
    }
    if (current.symbol == defaultPair().symbol) return r;
    r.action = PairReconcile::Fallback;
    r.pair = defaultPair();
    return r;
}

qint64 pairsRefreshDelayMs(qint64 lastAttemptMs, qint64 nowMs)
{
    return pairsRefreshAllowed(lastAttemptMs, nowMs) ? 0 : PairsRefreshGapMs - (nowMs - lastAttemptMs);
}

bool pairsStale(qint64 savedMs, qint64 nowMs)
{
    return savedMs <= 0 || savedMs > nowMs || nowMs - savedMs >= PairsMaxAgeMs;
}

bool pairsRefreshAllowed(qint64 lastAttemptMs, qint64 nowMs)
{
    return lastAttemptMs <= 0 || lastAttemptMs > nowMs || nowMs - lastAttemptMs >= PairsRefreshGapMs;
}

} // namespace Kraken

QVariantMap PairInfo::toVariant() const
{
    QVariantMap m;
    m.insert(QStringLiteral("symbol"), symbol);
    m.insert(QStringLiteral("base"), base());
    m.insert(QStringLiteral("quote"), quote());
    m.insert(QStringLiteral("legacy"), legacy);
    m.insert(QStringLiteral("decimals"), decimals);
    return m;
}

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
