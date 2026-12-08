#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "../src/kraken.h"
#include "../src/pricefeed.h"

class TestKraken : public QObject
{
    Q_OBJECT

private slots:
    void restOhlc()
    {
        const QByteArray body =
            "{\"error\":[],\"result\":{\"XXBTZUSD\":["
            "[1796384400,\"51076.4\",\"51096.4\",\"51043.9\",\"51088.2\",\"51072.8\",\"7.97\",157],"
            "[1796384340,\"51087.7\",\"51095.2\",\"51060.3\",\"51083.1\",\"51077.1\",\"0.44\",119]"
            "],\"last\":1796384400}}";
        QString err;
        const QVector<Candle> c = Kraken::parseRestOhlc(body, &err);
        QCOMPARE(c.size(), 2);
        QVERIFY(err.isEmpty());
        QCOMPARE(c[0].t, qint64(1796384340) * 1000);     // sorted oldest first
        QCOMPARE(c[1].o, 51076.4);
        QCOMPARE(c[1].h, 51096.4);
        QCOMPARE(c[1].l, 51043.9);
        QCOMPARE(c[1].c, 51088.2);
        QCOMPARE(c[1].v, 7.97);
    }

    void restError()
    {
        QString err;
        QVERIFY(Kraken::parseRestOhlc("{\"error\":[\"EQuery:Unknown asset pair\"]}", &err).isEmpty());
        QCOMPARE(err, QStringLiteral("EQuery:Unknown asset pair"));
        QVERIFY(Kraken::parseRestOhlc("not json", &err).isEmpty());
        QCOMPARE(err, QStringLiteral("bad JSON"));
    }

    void isoUtc()
    {
        QCOMPARE(Kraken::parseIsoUtc(QStringLiteral("2026-12-04T23:31:00.000000000Z")),
                 qint64(1796427060) * 1000);
        QCOMPARE(Kraken::parseIsoUtc(QStringLiteral("garbage")), qint64(-1));
    }

    void wsCandleAndTicker()
    {
        const QJsonObject o = QJsonDocument::fromJson(
            "{\"symbol\":\"BTC/USD\",\"open\":46036.1,\"high\":46047.5,\"low\":45527.0,\"close\":45733.5,"
            "\"trades\":488,\"volume\":62.77,\"vwap\":45738.7,"
            "\"interval_begin\":\"2026-12-04T23:40:00.000000000Z\",\"interval\":1}").object();
        const Candle c = Kraken::candleFromWs(o);
        QCOMPARE(c.t, qint64(1796427600) * 1000);
        QCOMPARE(c.o, 46036.1);
        QCOMPARE(c.c, 45733.5);
        QCOMPARE(c.v, 62.77);

        const QJsonObject t = QJsonDocument::fromJson(
            "{\"symbol\":\"BTC/USD\",\"last\":45732.1,\"high\":53518.3,\"low\":42500.0,"
            "\"change\":-7158.4,\"change_pct\":-13.53}").object();
        const Ticker tk = Kraken::tickerFromWs(t);
        QVERIFY(tk.valid);
        QCOMPARE(tk.last, 45732.1);
        QCOMPARE(tk.changePct, -13.53);
    }

    void subscribe()
    {
        const QJsonObject m = QJsonDocument::fromJson(
            Kraken::subscribeMessage(QStringLiteral("ohlc"), QStringLiteral("ETH/EUR"), 5, true)).object();
        QCOMPARE(m.value("method").toString(), QStringLiteral("subscribe"));
        const QJsonObject p = m.value("params").toObject();
        QCOMPARE(p.value("channel").toString(), QStringLiteral("ohlc"));
        QCOMPARE(p.value("interval").toInt(), 5);
        QCOMPARE(p.value("snapshot").toBool(), true);
        QCOMPARE(p.value("symbol").toArray().first().toString(), QStringLiteral("ETH/EUR"));
        QVERIFY(!Kraken::subscribeMessage(QStringLiteral("ticker"), QStringLiteral("ETH/EUR")).contains("interval"));
    }

    void wsSymbolMapsLegacyNames()
    {
        QCOMPARE(Kraken::wsSymbol(QStringLiteral("XBT/USD")), QStringLiteral("BTC/USD"));
        QCOMPARE(Kraken::wsSymbol(QStringLiteral("XRP/XBT")), QStringLiteral("XRP/BTC"));
        QCOMPARE(Kraken::wsSymbol(QStringLiteral("XDG/USD")), QStringLiteral("DOGE/USD"));
        QCOMPARE(Kraken::wsSymbol(QStringLiteral("ETH/EUR")), QStringLiteral("ETH/EUR"));
        QCOMPARE(Kraken::wsSymbol(QStringLiteral("AIXBT/EUR")), QStringLiteral("AIXBT/EUR"));   // whole parts only
    }

    void assetPairs()
    {
        const QByteArray body =
            "{\"error\":[],\"result\":{"
            "\"XETHZEUR\":{\"altname\":\"ETHEUR\",\"wsname\":\"ETH/EUR\",\"aclass_base\":\"currency\","
            "\"aclass_quote\":\"currency\",\"pair_decimals\":2,\"status\":\"online\"},"
            "\"XXBTZUSD\":{\"altname\":\"XBTUSD\",\"wsname\":\"XBT/USD\",\"aclass_base\":\"currency\","
            "\"aclass_quote\":\"currency\",\"pair_decimals\":1,\"status\":\"online\"},"
            "\"XXDGXXBT\":{\"altname\":\"XDGXBT\",\"wsname\":\"XDG/XBT\",\"pair_decimals\":9,\"status\":\"online\"},"
            "\"OLD\":{\"altname\":\"OLDUSD\",\"wsname\":\"OLD/USD\",\"pair_decimals\":2,\"status\":\"cancel_only\"},"
            "\"AAPLUSD\":{\"altname\":\"AAPLUSD\",\"wsname\":\"AAPL/USD\",\"aclass_base\":\"tokenized_asset\","
            "\"aclass_quote\":\"currency\",\"pair_decimals\":2,\"status\":\"online\"},"
            "\"NOWS\":{\"altname\":\"NOWSUSD\",\"pair_decimals\":2,\"status\":\"online\"}"
            "}}";
        QString err;
        const QVector<PairInfo> p = Kraken::parseAssetPairs(body, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(p.size(), 3);                                   // online, currency, with a wsname
        QCOMPARE(p[0].symbol, QStringLiteral("BTC/USD"));        // sorted by symbol
        QCOMPARE(p[0].rest, QStringLiteral("XBTUSD"));
        QCOMPARE(p[0].legacy, QStringLiteral("XBT/USD"));
        QCOMPARE(p[0].decimals, 1);
        QCOMPARE(p[1].symbol, QStringLiteral("DOGE/BTC"));
        QCOMPARE(p[1].decimals, 9);
        QCOMPARE(p[2].symbol, QStringLiteral("ETH/EUR"));
        QCOMPARE(p[2].base(), QStringLiteral("ETH"));
        QCOMPARE(p[2].quote(), QStringLiteral("EUR"));

        QVERIFY(Kraken::parseAssetPairs("{\"error\":[\"EGeneral:Internal error\"]}", &err).isEmpty());
        QCOMPARE(err, QStringLiteral("EGeneral:Internal error"));
        QVERIFY(Kraken::parseAssetPairs("nope", &err).isEmpty());
    }

    void fiatPairsAreDropped()
    {
        for (const char *w : {"EUR/USD", "AUD/JPY", "USD/AED", "GBP/USD", "USD/CAD", "ZUSD/ZEUR", "EUR/XOF"})
            QVERIFY2(Kraken::isFiatPair(QString::fromLatin1(w)), w);
        // crypto/fiat, crypto/crypto, stablecoins, PAXG and Z-named coins stay
        for (const char *w : {"XBT/USD", "ETH/XBT", "USDT/EUR", "USDC/USD", "PAXG/USD", "ZRX/USD", "ZK/EUR",
                              "ZRO/USD", "USD/USDT", "XBT"})
            QVERIFY2(!Kraken::isFiatPair(QString::fromLatin1(w)), w);

        const QByteArray body =
            "{\"error\":[],\"result\":{"
            "\"ZEURZUSD\":{\"altname\":\"EURUSD\",\"wsname\":\"EUR/USD\",\"pair_decimals\":5,\"status\":\"online\"},"
            "\"ZUSDZCAD\":{\"altname\":\"USDCAD\",\"wsname\":\"USD/CAD\",\"pair_decimals\":5,\"status\":\"online\"},"
            "\"USDTEUR\":{\"altname\":\"USDTEUR\",\"wsname\":\"USDT/EUR\",\"pair_decimals\":4,\"status\":\"online\"},"
            "\"ZRXUSD\":{\"altname\":\"ZRXUSD\",\"wsname\":\"ZRX/USD\",\"pair_decimals\":5,\"status\":\"online\"},"
            "\"PAXGUSD\":{\"altname\":\"PAXGUSD\",\"wsname\":\"PAXG/USD\",\"pair_decimals\":2,\"status\":\"online\"}"
            "}}";
        const QVector<PairInfo> p = Kraken::parseAssetPairs(body);
        QStringList symbols;
        for (const PairInfo &x : p) symbols << x.symbol;
        QCOMPARE(symbols, (QStringList{"PAXG/USD", "USDT/EUR", "ZRX/USD"}));
    }

    void pairsCacheRoundTrip()
    {
        const QVector<PairInfo> in{Kraken::defaultPair()};
        qint64 saved = 0;
        const QVector<PairInfo> out = Kraken::pairsFromJson(Kraken::pairsToJson(in, 1234567890123LL), &saved);
        QCOMPARE(out.size(), 1);
        QVERIFY(out[0] == in[0]);
        QCOMPARE(out[0].legacy, QStringLiteral("XBT/USD"));
        QCOMPARE(saved, 1234567890123LL);
        QVERIFY(Kraken::pairsFromJson("garbage", &saved).isEmpty());
        QCOMPARE(saved, qint64(0));
    }

    void defaultPairIsBtcUsd()
    {
        const PairInfo d = Kraken::defaultPair();
        QCOMPARE(d.symbol, QStringLiteral("BTC/USD"));
        QCOMPARE(d.rest, QStringLiteral("XBTUSD"));
        QCOMPARE(d.decimals, 1);
        QVERIFY(d.isValid());

        QTemporaryDir dir;
        QSettings none(dir.path() + "/none.ini", QSettings::IniFormat);
        QVERIFY(Kraken::loadPair(none) == d);                   // no settings: BTC/USD
        QCOMPARE(Kraken::loadPair(none).decimals, 1);

        QSettings bad(dir.path() + "/bad.ini", QSettings::IniFormat);
        bad.setValue("pair/symbol", "garbage");
        QVERIFY(Kraken::loadPair(bad) == d);                    // malformed: BTC/USD
    }

    void pairSettingsRoundTrip()
    {
        QTemporaryDir dir;
        QSettings s(dir.path() + "/s.ini", QSettings::IniFormat);
        PairInfo p;
        p.rest = "ETHEUR";
        p.symbol = "ETH/EUR";
        p.legacy = "ETH/EUR";
        p.decimals = 2;
        Kraken::savePair(s, p);
        const PairInfo q = Kraken::loadPair(s);
        QVERIFY(q == p);
        QCOMPARE(q.decimals, 2);
    }

    void rejectedPairDetection()
    {
        QVERIFY(Kraken::isUnknownPairError(QStringLiteral("EQuery:Unknown asset pair")));
        QVERIFY(!Kraken::isUnknownPairError(QStringLiteral("EGeneral:Too many requests")));
        QVERIFY(!Kraken::isUnknownPairError(QString()));

        auto obj = [](const char *json) { return QJsonDocument::fromJson(json).object(); };
        QVERIFY(Kraken::isUnsupportedPairAck(obj(
            "{\"error\":\"Currency pair not supported XAU/USD\",\"method\":\"subscribe\","
            "\"success\":false,\"time_in\":\"x\"}")));
        QVERIFY(!Kraken::isUnsupportedPairAck(obj(
            "{\"method\":\"subscribe\",\"result\":{\"channel\":\"ohlc\"},\"success\":true}")));
        QVERIFY(!Kraken::isUnsupportedPairAck(obj(
            "{\"error\":\"Subscription depth not supported\",\"method\":\"subscribe\",\"success\":false}")));
        QVERIFY(!Kraken::isUnsupportedPairAck(obj("{\"channel\":\"heartbeat\"}")));
    }

    void pairListStaleness()
    {
        const qint64 now = 1796427600000LL;
        const qint64 hour = 3600 * 1000;
        QVERIFY(Kraken::pairsStale(0, now));                         // never downloaded
        QVERIFY(!Kraken::pairsStale(now - 23 * hour, now));
        QVERIFY(Kraken::pairsStale(now - 24 * hour, now));
        QVERIFY(Kraken::pairsStale(now - 30 * hour, now));
        QVERIFY(Kraken::pairsStale(now + hour, now));                // clock went backwards

        QVERIFY(Kraken::pairsRefreshAllowed(0, now));
        QVERIFY(!Kraken::pairsRefreshAllowed(now - 4 * 60 * 1000, now));
        QVERIFY(Kraken::pairsRefreshAllowed(now - 5 * 60 * 1000, now));
    }

    void rejectedPairRecheckIsDeferred()
    {
        const qint64 now = 1796427600000LL;
        QCOMPARE(Kraken::pairsRefreshDelayMs(0, now), qint64(0));                  // never tried
        QCOMPARE(Kraken::pairsRefreshDelayMs(now - 60 * 1000, now), qint64(4 * 60 * 1000));
        QCOMPARE(Kraken::pairsRefreshDelayMs(now - 5 * 60 * 1000, now), qint64(0));
        QCOMPARE(Kraken::pairsRefreshDelayMs(now + 1000, now), qint64(0));         // clock went backwards
    }

    void reconcileSelectedPair()
    {
        auto pair = [](const char *rest, const char *symbol, int decimals) {
            PairInfo p;
            p.rest = QString::fromLatin1(rest);
            p.symbol = QString::fromLatin1(symbol);
            p.decimals = decimals;
            return p;
        };
        const QVector<PairInfo> list = {pair("ETHEUR", "ETH/EUR", 2), pair("XBTUSD", "BTC/USD", 1)};

        PairReconcile r = Kraken::reconcilePair(list, pair("ETHEUR", "ETH/EUR", 2));
        QCOMPARE(r.action, PairReconcile::Keep);

        r = Kraken::reconcilePair(list, pair("ETHEUR", "ETH/EUR", 4));          // decimals changed
        QCOMPARE(r.action, PairReconcile::Update);
        QCOMPARE(r.pair.decimals, 2);
        QVERIFY(!r.restChanged);

        r = Kraken::reconcilePair(list, pair("XETHZEUR", "ETH/EUR", 2));        // REST name changed
        QCOMPARE(r.action, PairReconcile::Update);
        QCOMPARE(r.pair.rest, QStringLiteral("ETHEUR"));
        QVERIFY(r.restChanged);

        r = Kraken::reconcilePair(list, pair("OLDUSD", "OLD/USD", 2));          // gone: default pair
        QCOMPARE(r.action, PairReconcile::Fallback);
        QCOMPARE(r.pair.symbol, QStringLiteral("BTC/USD"));

        // first start without settings: the default pair, even when the list lacks it
        QTemporaryDir dir;
        QSettings empty(dir.path() + QStringLiteral("/none.ini"), QSettings::IniFormat);
        const PairInfo start = Kraken::loadPair(empty);
        QCOMPARE(start.symbol, QStringLiteral("BTC/USD"));
        QCOMPARE(Kraken::reconcilePair({pair("ETHEUR", "ETH/EUR", 2)}, start).action, PairReconcile::Keep);
        QCOMPARE(Kraken::reconcilePair(list, start).action, PairReconcile::Keep);
    }

    void series()
    {
        CandleSeries s(3);
        auto mk = [](qint64 t, double c) { Candle x; x.t = t; x.o = x.h = x.l = x.c = c; return x; };
        QVERIFY(s.upsert(mk(100, 1)));
        QVERIFY(s.upsert(mk(300, 3)));
        QVERIFY(s.upsert(mk(200, 2)));            // gap filled in order
        QCOMPARE(s.items()[1].t, qint64(200));
        QVERIFY(s.upsert(mk(300, 3.5)));          // update in place
        QCOMPARE(s.items().size(), 3);
        QCOMPARE(s.last().c, 3.5);
        QVERIFY(s.upsert(mk(400, 4)));            // oldest dropped
        QCOMPARE(s.items().first().t, qint64(200));
        QVERIFY(!s.upsert(mk(50, 0)));            // too old
        QVERIFY(!s.upsert(mk(0, 0)));             // invalid
        const QVariantList v = s.toVariant(2);
        QCOMPARE(v.size(), 2);
        QCOMPARE(v.first().toMap().value("t").toDouble(), 300.0);
        QCOMPARE(s.toVariant().size(), 3);
    }

    // Cover mode: while the cover is visible and the app is inactive, the feed polls
    // Kraken's REST API for the app's interval and candle count every 5 minutes into
    // the same series the chart shows.
    void coverPoll()
    {
        // int() so the constant is read by value: QCOMPARE would otherwise odr-use it
        // and the test binary does not link pricefeed.cpp.
        QCOMPARE(int(PriceFeed::PollMs), 5 * 60 * 1000);

        const qint64 now = 1796427600;
        QCOMPARE(PriceFeed::pollSinceSecs(5, 60, now), now - 65 * 5 * 60);   // 60 + 5 slack
        QCOMPARE(PriceFeed::pollSinceSecs(1, 15, now), now - 20 * 60);
        QCOMPARE(PriceFeed::pollSinceSecs(1440, 240, now), now - 245 * 1440 * 60);

        // The largest window (visibleCount 240 of 1-day candles) must stay within the
        // 720 candles Kraken's OHLC endpoint returns per request.
        const qint64 windowSecs = now - PriceFeed::pollSinceSecs(1440, 240, now);
        QVERIFY(windowSecs / (1440 * 60) <= 720);
    }
};

QTEST_APPLESS_MAIN(TestKraken)
#include "tst_kraken.moc"
