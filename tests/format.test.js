// Tests for qml/js/format.js, run with Node:  node --test "tests/*.test.js"
// The file is a QML JavaScript library, so it is loaded into a sandbox with a stub
// Qt.locale() and Qt's Number.toLocaleString(locale, "f", decimals) faked as Finnish
// formatting (space thousands separator, comma decimal).
"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

function load() {
    const src = fs.readFileSync(path.join(__dirname, "..", "qml", "js", "format.js"), "utf8")
        .replace(/^\.pragma library$/m, "");
    const ctx = vm.createContext({ Qt: { locale: () => "fi_FI" } });
    vm.runInContext(`
        Number.prototype.toLocaleString = function (loc, fmt, decimals) {
            const [i, f] = Math.abs(this).toFixed(decimals).split(".");
            const grouped = i.replace(/\\B(?=(\\d{3})+(?!\\d))/g, " ");
            return (this < 0 ? "-" : "") + grouped + (f ? "," + f : "");
        };`, ctx);
    vm.runInContext(src, ctx);
    return ctx;
}

const F = load();

test("price formats with locale separators and default 1 decimal", () => {
    assert.equal(F.price(45732.1), "45 732,1");
    assert.equal(F.price("45732.1", 2), "45 732,10");
    assert.equal(F.price(100000, 0), "100 000");
});

test("price shows a dash for missing, invalid or non-positive values", () => {
    for (const v of [undefined, null, "", "abc", NaN, Infinity, 0, -5])
        assert.equal(F.price(v), "–", String(v));
});

test("pct signs with + and a real minus, none when it rounds to zero", () => {
    assert.equal(F.pct(1.234), "+1,23 %");
    assert.equal(F.pct(-0.4), "−0,40 %");
    assert.equal(F.pct(0.004), "0,00 %");
    assert.equal(F.pct(-0.004), "0,00 %");
    assert.equal(F.pct(undefined), "");
});

test("seriesChange is first open to last close in percent", () => {
    const bars = [{ o: 100, c: 101 }, { o: 101, c: 110 }];
    assert.equal(F.seriesChange(bars), 10);
    assert.ok(Number.isNaN(F.seriesChange([])));
    assert.ok(Number.isNaN(F.seriesChange(null)));
    assert.ok(Number.isNaN(F.seriesChange([{ o: 0, c: 1 }])));
});

test("intervalLabel names minutes, hours and days", () => {
    assert.equal(F.intervalLabel(1), "1m");
    assert.equal(F.intervalLabel(15), "15m");
    assert.equal(F.intervalLabel(60), "1h");
    assert.equal(F.intervalLabel(240), "4h");
    assert.equal(F.intervalLabel(1440), "1d");
});

test("spanLabel rounds to one decimal", () => {
    assert.equal(F.spanLabel(175), "2.9h");
    assert.equal(F.spanLabel(60), "1h");
    assert.equal(F.spanLabel(2880), "2d");
    assert.equal(F.spanLabel(45), "45m");
});
