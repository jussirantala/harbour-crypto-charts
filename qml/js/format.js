.pragma library
// Number formatting in the device locale (Finnish: "45 732,10").

function valid(v) {
    return v !== undefined && v !== null && v !== "" && isFinite(Number(v))
}

function price(v, decimals) {
    if (!valid(v) || Number(v) <= 0)
        return "–"
    return Number(v).toLocaleString(Qt.locale(), "f", decimals === undefined ? 1 : decimals)
}

// "+1,23 %" / "−0,40 %"; no sign when it rounds to zero
function pct(v) {
    if (!valid(v))
        return ""
    var r = Math.round(Math.abs(Number(v)) * 100)
    var sign = r === 0 ? "" : Number(v) > 0 ? "+" : "−"
    return sign + (r / 100).toLocaleString(Qt.locale(), "f", 2) + " %"
}

// percent change from the first candle's open to the last close
function seriesChange(bars) {
    if (!bars || bars.length < 1 || !(bars[0].o > 0))
        return NaN
    return (bars[bars.length - 1].c - bars[0].o) / bars[0].o * 100
}

function intervalLabel(m) {
    return m >= 1440 ? (m / 1440) + "d" : m >= 60 ? (m / 60) + "h" : m + "m"
}

// Chart span, e.g. 35 candles x 5 min = 175 min -> "2.9h" (one decimal)
function spanLabel(m) {
    return m >= 1440 ? Math.round(m / 1440 * 10) / 10 + "d"
        : m >= 60 ? Math.round(m / 60 * 10) / 10 + "h"
        : m + "m"
}
