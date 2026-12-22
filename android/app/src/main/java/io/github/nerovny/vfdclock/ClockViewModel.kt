package io.github.nerovny.vfdclock

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.launch
import org.json.JSONObject
import java.util.TimeZone

class ClockViewModel(app: Application) : AndroidViewModel(app) {

    val ble = ClockBle(app)
    val status = MutableStateFlow<ClockStatus?>(null)
    val config = MutableStateFlow<ClockConfig?>(null)

    /** One-shot text for the snackbar. */
    val message = MutableStateFlow<String?>(null)

    init {
        viewModelScope.launch {
            ble.state.collectLatest { state ->
                if (state != ClockBle.State.READY) {
                    status.value = null
                    return@collectLatest
                }
                // Every connection sets the clock from the phone and reloads the settings
                guarded {
                    sendTime()
                    config.value = ClockConfig.parse(ble.request(command("get")).getJSONObject("cfg"))
                }
                while (true) {
                    try {
                        status.value = ClockStatus.parse(ble.request(command("status")))
                    } catch (e: CancellationException) {
                        throw e
                    } catch (_: Exception) {
                        // the link state change will end this loop
                    }
                    delay(1000)
                }
            }
        }
    }

    fun connect() = ble.connect()

    fun disconnect() = ble.disconnect()

    fun syncTime() = send {
        sendTime()
        message.value = "Время синхронизировано"
    }

    /** Sends only the changed keys, the clock answers with the complete configuration. */
    fun update(patch: JSONObject) = send {
        val res = ble.request(command("set").put("cfg", patch))
        config.value = ClockConfig.parse(res.getJSONObject("cfg"))
    }

    fun setAlarms(alarms: List<Alarm>) = update(JSONObject().put("alarms", alarms.alarmsJson()))

    fun setTickers(tickers: List<Ticker>) = update(JSONObject().put("tickers", tickers.tickersJson()))

    /** seconds = 0 cancels the timer. */
    fun setTimer(index: Int, seconds: Int) = send {
        status.value = ClockStatus.parse(ble.request(command("timer").put("i", index).put("sec", seconds)))
    }

    fun stopRing() = send { ble.request(command("stop")) }

    fun beep() = send { ble.request(command("beep")) }

    /** 0 = the date, 1.. = ticker number. */
    fun showPage(number: Int) = send { ble.request(command("show").put("n", number)) }

    private suspend fun sendTime() {
        val now = System.currentTimeMillis()
        val tzMinutes = TimeZone.getDefault().getOffset(now) / 60_000
        // +1 s covers most of the transfer delay and the truncation to whole seconds
        ble.request(command("time").put("t", now / 1000 + 1).put("tz", tzMinutes))
    }

    private fun command(name: String) = JSONObject().put("cmd", name)

    private fun send(block: suspend () -> Unit) {
        viewModelScope.launch { guarded(block) }
    }

    private suspend fun guarded(block: suspend () -> Unit) {
        try {
            block()
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            message.value = e.message ?: "Ошибка"
        }
    }

    override fun onCleared() {
        ble.disconnect()
    }
}
