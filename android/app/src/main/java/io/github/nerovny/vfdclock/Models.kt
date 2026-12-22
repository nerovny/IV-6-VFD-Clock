package io.github.nerovny.vfdclock

import org.json.JSONArray
import org.json.JSONObject

// Data exchanged with the clock. The field names match the firmware (src/settings.cpp, src/main.cpp).

const val MAX_ALARMS = 8
const val MAX_TICKERS = 6

data class Alarm(
    val en: Boolean = true,
    val h: Int = 7,
    val m: Int = 0,
    val days: Int = 0,   // bit0 = Monday ... bit6 = Sunday, 0 = once
) {
    fun toJson(): JSONObject = JSONObject().put("en", en).put("h", h).put("m", m).put("days", days)
}

data class Ticker(
    val name: String = "",
    val url: String = "",
    val path: String = "",
    val dec: Int = -1,     // decimal places, -1 = automatic
    val every: Int = 10,   // refresh period, minutes
) {
    fun toJson(): JSONObject =
        JSONObject().put("name", name).put("url", url).put("path", path).put("dec", dec).put("every", every)
}

data class ClockConfig(
    val bright: Int,
    val nightEn: Boolean,
    val nightBright: Int,
    val nightFrom: Int,
    val nightTo: Int,
    val tz: Int,
    val colonBlink: Boolean,
    val chime: Boolean,
    val showDate: Boolean,
    val infoEvery: Int,
    val infoFor: Int,
    val ssid: String,
    val passSet: Boolean,
    val ntp: String,
    val alarms: List<Alarm>,
    val tickers: List<Ticker>,
) {
    companion object {
        fun parse(o: JSONObject): ClockConfig {
            val alarms = o.optJSONArray("alarms").objects().map {
                Alarm(it.optBoolean("en"), it.optInt("h"), it.optInt("m"), it.optInt("days"))
            }
            val tickers = o.optJSONArray("tickers").objects().map {
                Ticker(
                    it.optString("name"), it.optString("url"), it.optString("path"),
                    it.optInt("dec", -1), it.optInt("every", 10),
                )
            }
            return ClockConfig(
                bright = o.optInt("bright", 255),
                nightEn = o.optBoolean("nightEn"),
                nightBright = o.optInt("nightBright", 40),
                nightFrom = o.optInt("nightFrom", 23 * 60),
                nightTo = o.optInt("nightTo", 7 * 60),
                tz = o.optInt("tz"),
                colonBlink = o.optBoolean("colonBlink", true),
                chime = o.optBoolean("chime"),
                showDate = o.optBoolean("showDate"),
                infoEvery = o.optInt("infoEvery", 30),
                infoFor = o.optInt("infoFor", 4),
                ssid = o.optString("ssid"),
                passSet = o.optBoolean("passSet"),
                ntp = o.optString("ntp"),
                alarms = alarms,
                tickers = tickers,
            )
        }
    }
}

data class TickerStatus(val ok: Boolean, val err: Int, val value: Double, val age: Int)

data class TimerStatus(val left: Int, val dur: Int)

data class ClockStatus(
    val fw: String,
    val t: Long,          // UTC, seconds
    val valid: Boolean,
    val tz: Int,
    val ring: Boolean,
    val wifi: Boolean,
    val ip: String,
    val rssi: Int,
    val tick: List<TickerStatus>,
    val tmr: List<TimerStatus>,
) {
    companion object {
        fun parse(o: JSONObject) = ClockStatus(
            fw = o.optString("fw"),
            t = o.optLong("t"),
            valid = o.optBoolean("valid"),
            tz = o.optInt("tz"),
            ring = o.optBoolean("ring"),
            wifi = o.optBoolean("wifi"),
            ip = o.optString("ip"),
            rssi = o.optInt("rssi"),
            tick = o.optJSONArray("tick").objects().map {
                TickerStatus(it.optBoolean("ok"), it.optInt("err"), it.optDouble("v", 0.0), it.optInt("age"))
            },
            tmr = o.optJSONArray("tmr").objects().map { TimerStatus(it.optInt("left"), it.optInt("dur")) },
        )
    }
}

fun List<Alarm>.alarmsJson(): JSONArray = JSONArray().also { a -> forEach { a.put(it.toJson()) } }

fun List<Ticker>.tickersJson(): JSONArray = JSONArray().also { a -> forEach { a.put(it.toJson()) } }

private fun JSONArray?.objects(): List<JSONObject> =
    if (this == null) emptyList() else (0 until length()).mapNotNull { optJSONObject(it) }

/** Ready-made sources for the "Info" tab. All of them return JSON without an API key. */
val TICKER_PRESETS = listOf(
    Ticker("BTC/USD", "https://api.coingecko.com/api/v3/simple/price?ids=bitcoin&vs_currencies=usd", "bitcoin.usd", 0, 5),
    Ticker("ETH/USD", "https://api.coingecko.com/api/v3/simple/price?ids=ethereum&vs_currencies=usd", "ethereum.usd", -1, 5),
    Ticker("BTC/USDT Binance", "https://api.binance.com/api/v3/ticker/price?symbol=BTCUSDT", "price", 0, 5),
    Ticker("USD/RUB ЦБ", "https://www.cbr-xml-daily.ru/daily_json.js", "Valute.USD.Value", 2, 60),
    Ticker("EUR/RUB ЦБ", "https://www.cbr-xml-daily.ru/daily_json.js", "Valute.EUR.Value", 2, 60),
    Ticker(
        "Температура",
        "https://api.open-meteo.com/v1/forecast?latitude=55.75&longitude=37.62&current=temperature_2m",
        "current.temperature_2m", 2, 15,
    ),
)
