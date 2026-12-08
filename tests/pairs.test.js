// Tests for qml/js/pairs.js (the pair picker's search), run with Node:  node --test "tests/*.test.js"
"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const src = fs.readFileSync(path.join(__dirname, "..", "qml", "js", "pairs.js"), "utf8")
    .replace(/^\.pragma library$/m, "");
const ctx = vm.createContext({});
vm.runInContext(src, ctx);
const P = ctx;

function pair(legacy, decimals) {
    const map = { XBT: "BTC", XDG: "DOGE" };     // whole parts only, as Kraken::wsSymbol
    const sym = legacy.split("/").map((x) => map[x] || x).join("/");
    const [base, quote] = sym.split("/");
    return { symbol: sym, base, quote, legacy, decimals: decimals || 2 };
}

const pairs = [
    pair("AIXBT/EUR"), pair("ETH/EUR"), pair("ETH/USD"), pair("ETH/XBT"), pair("ETHW/EUR"),
    pair("EUR/USD"), pair("XBT/EUR"), pair("XBT/USD", 1), pair("XDG/USD"), pair("XRP/USDT"),
];
const plain = (x) => JSON.parse(JSON.stringify(x));      // the vm context has its own Array
const symbols = (r) => plain(r.map((p) => p.symbol));

test("empty query keeps everything in order, quote filter narrows it", () => {
    assert.equal(P.filterPairs(pairs, "", "").length, pairs.length);
    assert.equal(P.filterPairs(pairs, "  ", "").length, pairs.length);
    assert.deepEqual(symbols(P.filterPairs(pairs, "", "USDT")), ["XRP/USDT"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "", "EUR")),
        ["AIXBT/EUR", "ETH/EUR", "ETHW/EUR", "BTC/EUR"]);
});

test("search is case-insensitive on base, quote and full pair", () => {
    assert.deepEqual(symbols(P.filterPairs(pairs, "ETH/E", "")), ["ETH/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "eth/eur", "")), ["ETH/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "ETH", "")).slice(0, 3), ["ETH/EUR", "ETH/USD", "ETH/BTC"]);
    assert.ok(symbols(P.filterPairs(pairs, "usdt", "")).includes("XRP/USDT"));
});

test("base matches come before quote matches, prefixes and substrings", () => {
    assert.deepEqual(symbols(P.filterPairs(pairs, "eth", "")), ["ETH/EUR", "ETH/USD", "ETH/BTC", "ETHW/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "eur", "")),
        ["EUR/USD", "AIXBT/EUR", "ETH/EUR", "ETHW/EUR", "BTC/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "ai", "")), ["AIXBT/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "bt", "")).slice(0, 3), ["BTC/EUR", "BTC/USD", "AIXBT/EUR"]);   // prefixes before substrings
});

test("legacy names find the modern ones", () => {
    assert.deepEqual(symbols(P.filterPairs(pairs, "xbt", "")), ["BTC/EUR", "BTC/USD", "ETH/BTC", "AIXBT/EUR"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "xdg", "")), ["DOGE/USD"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "xbt/usd", "")), ["BTC/USD"]);
    assert.deepEqual(symbols(P.filterPairs(pairs, "btc", "USD")), ["BTC/USD"]);
});

test("typing a base lists its pairs before pairs quoted in it", () => {
    assert.deepEqual(symbols(P.filterPairs(pairs, "btc", "")), ["BTC/EUR", "BTC/USD", "ETH/BTC"]);
});

test("no match gives an empty list, missing input is tolerated", () => {
    assert.deepEqual(plain(P.filterPairs(pairs, "zzz", "")), []);
    assert.deepEqual(plain(P.filterPairs(null, "eth", "")), []);
});

test("topQuotes lists the most common quote currencies first", () => {
    assert.deepEqual(plain(P.topQuotes(pairs, 3)), ["EUR", "USD", "BTC"]);
    assert.deepEqual(plain(P.topQuotes(pairs, 10)), ["EUR", "USD", "BTC", "USDT"]);
    assert.deepEqual(plain(P.topQuotes([], 3)), []);
});
