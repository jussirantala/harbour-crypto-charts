#include <QJsonDocument>
#include <QJsonObject>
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
            Kraken::subscribeMessage(QStringLiteral("ohlc"), 5, true)).object();
        QCOMPARE(m.value("method").toString(), QStringLiteral("subscribe"));
        const QJsonObject p = m.value("params").toObject();
        QCOMPARE(p.value("channel").toString(), QStringLiteral("ohlc"));
        QCOMPARE(p.value("interval").toInt(), 5);
        QCOMPARE(p.value("snapshot").toBool(), true);
        QCOMPARE(p.value("symbol").toArray().first().toString(), QStringLiteral("BTC/USD"));
        QVERIFY(!Kraken::subscribeMessage(QStringLiteral("ticker")).contains("interval"));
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
