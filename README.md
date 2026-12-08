# Crypto Charts

Price and candlestick charts for any trading pair on [Kraken](https://www.kraken.com/),
for Sailfish OS, from its public market data API. No account or API key.

<img src="docs/screenshot.jpg" alt="Crypto Charts main page" width="300">

- **Live while open:** price, 24 h change, high and low, and candles stream over Kraken's
  WebSocket API.
- **Any Kraken pair:** tap the title (or pull down, "Select pair") to search all online
  currency pairs by base, quote or `BASE/QUOTE`, with a quote currency filter. Starts on
  BTC/USD; the pair, time frame and candle count are remembered. The pair list is cached and
  refreshed daily, and when Kraken rejects the selected pair.
- **Time frames:** 1 min, 5 min, 15 min, 1 h, 4 h and 1 day, with 15 to 240 candles shown.
- **Cover:** the same candles as the app (its time frame and candle count). When the app is
  in the background it polls Kraken's REST API every 5 minutes instead of keeping a
  WebSocket open.
- **Crypto only:** fiat/fiat pairs such as EUR/USD are not listed.

Not affiliated with Kraken. Not financial advice.

## Install

Download the RPM for your phone (`aarch64` for most current devices, `armv7hl` for older
32-bit ones) from the [latest release](https://github.com/jussirantala/harbour-crypto-charts/releases/latest)
and install it, for example:

```sh
devel-su pkcon install-local harbour-crypto-charts-*.aarch64.rpm
```

Needs Sailfish OS 4.6 or newer.

Version 0.2.0 is a new package, `harbour-crypto-charts`. It does not replace the old
`harbour-btc-chart` (0.1.x): uninstall that app yourself.

## Build

C++ (Qt 5.6) and QML. The RPM is built in the Sailfish OS Platform SDK, using the Docker
images by [coderus](https://hub.docker.com/u/coderus):

```sh
docker run --rm --privileged -v "$PWD:/share" coderus/sailfishos-platform-sdk-aarch64:4.6.0.13 \
    /bin/bash /share/tools/sdk-build.sh /share /share/output SailfishOS-4.6.0.13-aarch64
```

`tools/sdk-build.sh` runs the unit tests and then `rpmbuild`; the RPM ends up in `output/`
(make that directory writable for the container's user first). `tools/build-on-jaska.sh`
does the same on a remote Docker host over SSH.

## Tests

```sh
node --test "tests/*.test.js"                                     # QML formatting and pair search helpers
cd tests && qmake && make && ./tst_kraken                        # Kraken and pair list parsing (QtCore only)
```

Enable the git hooks once per clone with `git config core.hooksPath .githooks`: the
pre-commit hook runs the tests, and the commit-msg hook checks for
[Conventional Commits](https://www.conventionalcommits.org/).

## License

[PolyForm Noncommercial 1.0.0](LICENSE)
