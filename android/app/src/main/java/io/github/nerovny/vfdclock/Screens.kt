package io.github.nerovny.vfdclock

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimePicker
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import org.json.JSONObject
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

// ---------------------------------------------------------------------- helpers

private val DAY_NAMES = listOf("Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс")

private fun two(n: Int) = n.toString().padStart(2, '0')

private fun hhmm(minutes: Int) = "${two(minutes / 60)}:${two(minutes % 60)}"

private fun parseHhmm(text: String): Int? {
    val parts = text.trim().split(":", ".", " ")
    if (parts.size != 2) return null
    val h = parts[0].toIntOrNull() ?: return null
    val m = parts[1].toIntOrNull() ?: return null
    return if (h in 0..23 && m in 0..59) h * 60 + m else null
}

private fun duration(seconds: Int): String {
    val h = seconds / 3600
    val rest = "${two(seconds / 60 % 60)}:${two(seconds % 60)}"
    return if (h > 0) "$h:$rest" else rest
}

private fun daysText(days: Int): String = when (days and 0x7F) {
    0 -> "Один раз"
    0x7F -> "Каждый день"
    0x1F -> "По будням"
    0x60 -> "По выходным"
    else -> DAY_NAMES.filterIndexed { i, _ -> days and (1 shl i) != 0 }.joinToString(", ")
}

private fun tzText(minutes: Int): String {
    val sign = if (minutes < 0) "−" else "+"
    return "UTC$sign${abs(minutes) / 60}:${two(abs(minutes) % 60)}"
}

@Composable
private fun Screen(content: @Composable () -> Unit) {
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) { content() }
}

@Composable
private fun Section(title: String, content: @Composable () -> Unit) {
    Card(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            content()
        }
    }
}

@Composable
private fun SwitchRow(title: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(title, Modifier.weight(1f))
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

/** The value goes to the clock when the finger is lifted, not on every step. */
@Composable
private fun SliderRow(title: String, value: Int, range: IntRange, onDone: (Int) -> Unit) {
    var current by remember(value) { mutableFloatStateOf(value.toFloat()) }
    Column {
        Text("$title: ${current.roundToInt()}")
        Slider(
            value = current,
            onValueChange = { current = it },
            valueRange = range.first.toFloat()..range.last.toFloat(),
            onValueChangeFinished = { onDone(current.roundToInt()) },
        )
    }
}

@Composable
private fun Field(
    label: String,
    value: String,
    modifier: Modifier = Modifier,
    number: Boolean = false,
    password: Boolean = false,
    onChange: (String) -> Unit,
) {
    OutlinedTextField(
        value = value,
        onValueChange = onChange,
        label = { Text(label) },
        singleLine = true,
        modifier = modifier,
        visualTransformation = if (password) PasswordVisualTransformation() else androidx.compose.ui.text.input.VisualTransformation.None,
        keyboardOptions = KeyboardOptions(
            keyboardType = when {
                number -> KeyboardType.Number
                password -> KeyboardType.Password
                else -> KeyboardType.Text
            }
        ),
    )
}

// ---------------------------------------------------------------------- clock

@Composable
fun ClockScreen(vm: ClockViewModel, status: ClockStatus?, cfg: ClockConfig) = Screen {
    Section("Время на часах") {
        if (status == null) {
            Text("…")
        } else {
            val local = status.t + status.tz * 60L
            val day = Math.floorMod(local, 86400L).toInt()
            Text(
                "${two(day / 3600)}:${two(day / 60 % 60)}:${two(day % 60)}",
                style = MaterialTheme.typography.displayMedium,
                fontFamily = FontFamily.Monospace,
            )
            if (!status.valid) Text("Время ещё не установлено", color = MaterialTheme.colorScheme.error)
            Text("Часовой пояс ${tzText(status.tz)}")
            Text(if (status.wifi) "WiFi: ${status.ip}, ${status.rssi} dBm" else "WiFi не подключён")
        }
        Button(onClick = { vm.syncTime() }) { Text("Синхронизировать с телефоном") }
    }
    Section("Дисплей") {
        SliderRow("Яркость", cfg.bright, 4..255) { vm.update(JSONObject().put("bright", it)) }
        SwitchRow("Мигать двоеточием", cfg.colonBlink) { vm.update(JSONObject().put("colonBlink", it)) }
        SwitchRow("Сигнал каждый час", cfg.chime) { vm.update(JSONObject().put("chime", it)) }
    }
    status?.let { Text("Прошивка ${it.fw}", style = MaterialTheme.typography.bodySmall) }
}

// ---------------------------------------------------------------------- alarms

@Composable
fun AlarmsScreen(vm: ClockViewModel, cfg: ClockConfig) = Screen {
    // -1 = closed, alarms.size = a new alarm
    var editing by remember { mutableIntStateOf(-1) }
    val alarms = cfg.alarms

    if (alarms.isEmpty()) Text("Будильников пока нет")
    alarms.forEachIndexed { i, a ->
        Card(Modifier.fillMaxWidth()) {
            Row(Modifier.padding(start = 16.dp, end = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f).clickable { editing = i }.padding(vertical = 12.dp)) {
                    Text("${two(a.h)}:${two(a.m)}", style = MaterialTheme.typography.headlineMedium)
                    Text(daysText(a.days), style = MaterialTheme.typography.bodyMedium)
                }
                Switch(
                    checked = a.en,
                    onCheckedChange = { on -> vm.setAlarms(alarms.mapIndexed { j, x -> if (j == i) x.copy(en = on) else x }) },
                )
                IconButton(onClick = { vm.setAlarms(alarms.filterIndexed { j, _ -> j != i }) }) {
                    Icon(Icons.Filled.Delete, contentDescription = "Удалить")
                }
            }
        }
    }
    if (alarms.size < MAX_ALARMS) {
        Button(onClick = { editing = alarms.size }) { Text("Добавить будильник") }
    }

    if (editing >= 0) {
        AlarmDialog(
            initial = alarms.getOrNull(editing) ?: Alarm(),
            onDismiss = { editing = -1 },
            onSave = { saved ->
                vm.setAlarms(if (editing < alarms.size) alarms.mapIndexed { j, x -> if (j == editing) saved else x } else alarms + saved)
                editing = -1
            },
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun AlarmDialog(initial: Alarm, onDismiss: () -> Unit, onSave: (Alarm) -> Unit) {
    val time = rememberTimePickerState(initialHour = initial.h, initialMinute = initial.m, is24Hour = true)
    var days by remember { mutableIntStateOf(initial.days) }
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = {
            TextButton(onClick = { onSave(Alarm(true, time.hour, time.minute, days)) }) { Text("Сохранить") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        text = {
            Column(
                Modifier.verticalScroll(rememberScrollState()),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                TimePicker(state = time)
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    DAY_NAMES.forEachIndexed { i, name ->
                        val on = days and (1 shl i) != 0
                        Box(
                            Modifier
                                .size(34.dp)
                                .clip(CircleShape)
                                .background(if (on) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.surfaceVariant)
                                .clickable { days = days xor (1 shl i) },
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                name,
                                style = MaterialTheme.typography.labelMedium,
                                color = if (on) MaterialTheme.colorScheme.onPrimary else MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }
                }
                Text(daysText(days), style = MaterialTheme.typography.bodyMedium)
            }
        },
    )
}

// ---------------------------------------------------------------------- timers

private val TIMER_PRESETS_MIN = listOf(1, 3, 5, 10, 15, 20, 30, 60)

@Composable
fun TimersScreen(vm: ClockViewModel, status: ClockStatus?) = Screen {
    val timers = status?.tmr.orEmpty()
    var minutes by remember { mutableStateOf("") }
    var seconds by remember { mutableStateOf("") }

    fun start(totalSeconds: Int) {
        val free = timers.indexOfFirst { it.left == 0 }
        when {
            totalSeconds <= 0 -> vm.message.value = "Укажите время"
            free < 0 -> vm.message.value = "Все таймеры заняты"
            else -> vm.setTimer(free, totalSeconds)
        }
    }

    Section("Запущенные") {
        if (timers.none { it.left > 0 }) Text("Нет запущенных таймеров")
        timers.forEachIndexed { i, t ->
            if (t.left > 0) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(duration(t.left), style = MaterialTheme.typography.headlineMedium, fontFamily = FontFamily.Monospace)
                        Text("из ${duration(t.dur)}", style = MaterialTheme.typography.bodySmall)
                    }
                    OutlinedButton(onClick = { vm.setTimer(i, 0) }) { Text("Отмена") }
                }
            }
        }
        Text("Ближайший таймер показывается на лампах вместо времени", style = MaterialTheme.typography.bodySmall)
    }
    Section("Новый таймер") {
        TIMER_PRESETS_MIN.chunked(4).forEach { row ->
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                row.forEach { m ->
                    OutlinedButton(
                        onClick = { start(m * 60) },
                        modifier = Modifier.weight(1f),
                        contentPadding = androidx.compose.foundation.layout.PaddingValues(0.dp),
                    ) { Text("$m мин") }
                }
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Field("Мин", minutes, Modifier.weight(1f), number = true) { minutes = it }
            Field("Сек", seconds, Modifier.weight(1f), number = true) { seconds = it }
            Button(onClick = { start((minutes.toIntOrNull() ?: 0) * 60 + (seconds.toIntOrNull() ?: 0)) }) { Text("Старт") }
        }
    }
}

// ---------------------------------------------------------------------- info (tickers)

@Composable
fun InfoScreen(vm: ClockViewModel, status: ClockStatus?, cfg: ClockConfig) = Screen {
    var editing by remember { mutableIntStateOf(-1) }
    var every by remember(cfg.infoEvery) { mutableStateOf(cfg.infoEvery.toString()) }
    var showFor by remember(cfg.infoFor) { mutableStateOf(cfg.infoFor.toString()) }
    val tickers = cfg.tickers

    Section("Показ на лампах") {
        Text(
            "Часы по очереди показывают номер источника и его значение. " +
                "Лампы умеют только цифры: при двух знаках после запятой запятую заменяет двоеточие.",
            style = MaterialTheme.typography.bodySmall,
        )
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Field("Каждые, с (0 = выкл)", every, Modifier.weight(1f), number = true) { every = it }
            Field("Держать, с", showFor, Modifier.weight(1f), number = true) { showFor = it }
        }
        Button(onClick = {
            vm.update(JSONObject().put("infoEvery", every.toIntOrNull() ?: 0).put("infoFor", showFor.toIntOrNull() ?: 4))
        }) { Text("Применить") }
        SwitchRow("Показывать дату", cfg.showDate) { vm.update(JSONObject().put("showDate", it)) }
    }

    tickers.forEachIndexed { i, t ->
        val st = status?.tick?.getOrNull(i)
        Card(Modifier.fillMaxWidth()) {
            Row(Modifier.padding(start = 16.dp, end = 4.dp, top = 8.dp, bottom = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f).clickable { vm.showPage(i + 1) }) {
                    Text("${i + 1}. ${t.name.ifBlank { "без названия" }}", style = MaterialTheme.typography.titleMedium)
                    Text(
                        when {
                            st == null -> "…"
                            st.ok -> String.format(Locale.US, "%.2f", st.value) + "  (${st.age / 60} мин назад)" +
                                if (st.err != 0) ", ошибка ${st.err}" else ""
                            st.err != 0 -> "Ошибка ${st.err}"
                            else -> "Ожидание данных (нужен WiFi)"
                        },
                        style = MaterialTheme.typography.bodyMedium,
                    )
                    Text("Нажмите, чтобы показать на часах", style = MaterialTheme.typography.bodySmall)
                }
                IconButton(onClick = { editing = i }) { Icon(Icons.Filled.Edit, contentDescription = "Изменить") }
                IconButton(onClick = { vm.setTickers(tickers.filterIndexed { j, _ -> j != i }) }) {
                    Icon(Icons.Filled.Delete, contentDescription = "Удалить")
                }
            }
        }
    }
    if (tickers.size < MAX_TICKERS) {
        Button(onClick = { editing = tickers.size }) { Text("Добавить источник") }
    }

    if (editing >= 0) {
        TickerDialog(
            initial = tickers.getOrNull(editing),
            onDismiss = { editing = -1 },
            onSave = { saved ->
                vm.setTickers(if (editing < tickers.size) tickers.mapIndexed { j, x -> if (j == editing) saved else x } else tickers + saved)
                editing = -1
            },
        )
    }
}

@Composable
private fun TickerDialog(initial: Ticker?, onDismiss: () -> Unit, onSave: (Ticker) -> Unit) {
    val start = initial ?: TICKER_PRESETS.first()
    var name by remember { mutableStateOf(start.name) }
    var url by remember { mutableStateOf(start.url) }
    var path by remember { mutableStateOf(start.path) }
    var dec by remember { mutableStateOf(start.dec.toString()) }
    var every by remember { mutableStateOf(start.every.toString()) }
    var menu by remember { mutableStateOf(false) }

    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = {
            TextButton(
                enabled = url.startsWith("http"),
                onClick = {
                    onSave(
                        Ticker(
                            name.trim().take(15), url.trim(), path.trim(),
                            (dec.toIntOrNull() ?: -1).coerceIn(-1, 4), (every.toIntOrNull() ?: 10).coerceIn(1, 1440),
                        )
                    )
                },
            ) { Text("Сохранить") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Box {
                    OutlinedButton(onClick = { menu = true }) { Text("Выбрать готовый") }
                    DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                        TICKER_PRESETS.forEach { p ->
                            DropdownMenuItem(
                                text = { Text(p.name) },
                                onClick = {
                                    name = p.name; url = p.url; path = p.path
                                    dec = p.dec.toString(); every = p.every.toString()
                                    menu = false
                                },
                            )
                        }
                    }
                }
                Field("Название", name, Modifier.fillMaxWidth()) { name = it }
                OutlinedTextField(
                    value = url, onValueChange = { url = it.take(199) },
                    label = { Text("Адрес (JSON по HTTP/HTTPS)") }, modifier = Modifier.fillMaxWidth(), maxLines = 4,
                )
                Field("Путь к числу, например bitcoin.usd", path, Modifier.fillMaxWidth()) { path = it.take(63) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Field("Знаков (−1 авто)", dec, Modifier.weight(1f)) { dec = it }
                    Field("Обновлять, мин", every, Modifier.weight(1f), number = true) { every = it }
                }
            }
        },
    )
}

// ---------------------------------------------------------------------- settings

@Composable
fun SettingsScreen(vm: ClockViewModel, cfg: ClockConfig) = Screen {
    var ssid by remember(cfg.ssid) { mutableStateOf(cfg.ssid) }
    var pass by remember { mutableStateOf("") }
    var ntp by remember(cfg.ntp) { mutableStateOf(cfg.ntp) }
    var nightFrom by remember(cfg.nightFrom) { mutableStateOf(hhmm(cfg.nightFrom)) }
    var nightTo by remember(cfg.nightTo) { mutableStateOf(hhmm(cfg.nightTo)) }

    Section("WiFi") {
        Text("Нужен часам для точного времени (NTP) и данных из сети. Только 2,4 ГГц.", style = MaterialTheme.typography.bodySmall)
        Field("Сеть (SSID)", ssid, Modifier.fillMaxWidth()) { ssid = it.take(32) }
        Field(
            if (cfg.passSet) "Пароль (пусто = не менять)" else "Пароль",
            pass, Modifier.fillMaxWidth(), password = true,
        ) { pass = it.take(64) }
        Field("Сервер NTP", ntp, Modifier.fillMaxWidth()) { ntp = it.take(47) }
        Button(onClick = {
            val patch = JSONObject().put("ssid", ssid.trim()).put("ntp", ntp.trim())
            if (pass.isNotEmpty()) patch.put("pass", pass)
            vm.update(patch)
            pass = ""
        }) { Text("Сохранить") }
    }

    Section("Ночной режим") {
        SwitchRow("Приглушать ночью", cfg.nightEn) { vm.update(JSONObject().put("nightEn", it)) }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Field("С (ЧЧ:ММ)", nightFrom, Modifier.weight(1f)) { nightFrom = it }
            Field("До (ЧЧ:ММ)", nightTo, Modifier.weight(1f)) { nightTo = it }
            Button(onClick = {
                val from = parseHhmm(nightFrom)
                val to = parseHhmm(nightTo)
                if (from == null || to == null) vm.message.value = "Время в формате ЧЧ:ММ"
                else vm.update(JSONObject().put("nightFrom", from).put("nightTo", to))
            }) { Text("OK") }
        }
        SliderRow("Ночная яркость", cfg.nightBright, 0..255) { vm.update(JSONObject().put("nightBright", it)) }
    }

    Section("Прочее") {
        Text("Часовой пояс ${tzText(cfg.tz)} берётся с телефона при каждом подключении")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { vm.beep() }) { Text("Проверить звук") }
            OutlinedButton(onClick = { vm.disconnect() }) { Text("Отключиться") }
        }
    }
}
