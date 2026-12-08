.pragma library
// Trading pair search for the picker. A pair is {symbol, base, quote, legacy, decimals}:
// symbol "BTC/USD" (WebSocket v2 / display name), legacy "XBT/USD" (Kraken's older name).

// Pairs matching `query` (case-insensitive substring of base, quote, "BASE/QUOTE" or the
// legacy name, so "xbt" finds BTC and "xdg" finds DOGE) and, when `quote` is not empty, that
// quote currency. Exact ticker matches come first, then base prefixes, then the rest, each
// group in the input order.
function filterPairs(pairs, query, quote) {
    var q = (query || "").trim().toLowerCase()
    var out = []
    if (!pairs)
        return out
    for (var i = 0; i < pairs.length; ++i) {
        var p = pairs[i]
        if (quote && p.quote !== quote)
            continue
        if (q === "") {
            out.push({ p: p, rank: 0, i: i })
            continue
        }
        var rank = matchRank(p, q)
        if (rank >= 0)
            out.push({ p: p, rank: rank, i: i })
    }
    if (q !== "")
        out.sort(function (a, b) { return a.rank - b.rank || a.i - b.i })
    return out.map(function (e) { return e.p })
}

// -1: no match, 0: exact ticker (or full pair), 1: base starts with the query, 2: contains it
function matchRank(p, q) {
    var base = p.base.toLowerCase(), quote = p.quote.toLowerCase()
    var symbol = p.symbol.toLowerCase(), legacy = (p.legacy || "").toLowerCase()
    var legacyBase = legacy.split("/")[0], legacyQuote = legacy.split("/")[1] || ""
    if (q === base || q === quote || q === symbol || q === legacyBase || q === legacyQuote || q === legacy)
        return 0
    if (base.indexOf(q) === 0 || legacyBase.indexOf(q) === 0)
        return 1
    if (symbol.indexOf(q) >= 0 || legacy.indexOf(q) >= 0)
        return 2
    return -1
}

// The `n` most common quote currencies, most common first (ties alphabetical)
function topQuotes(pairs, n) {
    var count = {}
    for (var i = 0; pairs && i < pairs.length; ++i)
        count[pairs[i].quote] = (count[pairs[i].quote] || 0) + 1
    return Object.keys(count)
        .sort(function (a, b) { return count[b] - count[a] || (a < b ? -1 : a > b ? 1 : 0) })
        .slice(0, n)
}
