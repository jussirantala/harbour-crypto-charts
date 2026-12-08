# Agent instructions

## Commits

Use [Conventional Commits](https://www.conventionalcommits.org/) for every commit:

```
<type>(<optional scope>): <short summary in the imperative, no trailing period>

<optional body: what and why>
```

Types: `feat`, `fix`, `docs`, `test`, `refactor`, `perf`, `build`, `ci`, `chore`, `revert`.
Keep commits small and focused: one logical change each.

## Build

C++ (Qt 5.6) + QML. The phone has no Qt WebSockets/QtTest headers, so build in the
Sailfish SDK container on the `jaska` build host: `tools/build-on-jaska.sh` runs the unit
tests and the RPM build (`tools/sdk-build.sh`, rpmbuild under sb2; `mb2 build` is not used
because sudo fails in the container there), then copies the RPM back to `output/`.
The device's Qt WebSockets is 5.5: no `QWebSocket::open(QNetworkRequest)`.

## Tests

- `node --test "tests/*.test.js"`: QML helpers in `qml/js/format.js` and `qml/js/pairs.js` (pair search).
- `tests/tst_kraken.cpp` (QtTest, QtCore only): Kraken and AssetPairs parsing, pair settings, error detection, staleness and `CandleSeries`.
- The pre-commit hook (`git config core.hooksPath .githooks`) runs both; the C++ tests
  are skipped where QtTest is missing (the phone). CI runs everything.

## Release

Bump `Version:` in `rpm/harbour-crypto-charts.spec`, commit, then push a `v<version>` tag.
CI builds the aarch64, armv7hl and i486 RPMs against SFOS 4.6.0.13 and attaches them to the
GitHub release. Release tags are protected: they cannot be moved or deleted.
