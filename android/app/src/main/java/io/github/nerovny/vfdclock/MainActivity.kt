package io.github.nerovny.vfdclock

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Notifications
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            MaterialTheme(colorScheme = if (isSystemInDarkTheme()) darkColorScheme() else lightColorScheme()) {
                App()
            }
        }
    }
}

private val BLE_PERMISSIONS: Array<String> =
    if (Build.VERSION.SDK_INT >= 31) {
        arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
    } else {
        arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
    }

private enum class Tab(val title: String, val icon: ImageVector) {
    CLOCK("Часы", Icons.Filled.Home),
    ALARMS("Будильники", Icons.Filled.Notifications),
    TIMERS("Таймеры", Icons.Filled.DateRange),
    INFO("Инфо", Icons.Filled.Info),
    SETTINGS("Настройки", Icons.Filled.Settings),
}

@Composable
fun App(vm: ClockViewModel = viewModel()) {
    val state by vm.ble.state.collectAsStateWithLifecycle()
    val status by vm.status.collectAsStateWithLifecycle()
    val config by vm.config.collectAsStateWithLifecycle()
    val message by vm.message.collectAsStateWithLifecycle()
    val snackbar = remember { SnackbarHostState() }
    var tab by rememberSaveable { mutableIntStateOf(0) }
    val context = LocalContext.current

    val permissionLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { result ->
        if (result.values.all { it }) vm.connect()
        else vm.message.value = "Без разрешения Bluetooth приложение не найдёт часы"
    }

    // Connect right away when the permissions are already there
    LaunchedEffect(Unit) {
        val granted = BLE_PERMISSIONS.all {
            ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED
        }
        if (granted) vm.connect()
    }

    LaunchedEffect(message) {
        message?.let {
            snackbar.showSnackbar(it)
            vm.message.value = null
        }
    }

    val ready = state == ClockBle.State.READY
    val cfg = config
    Scaffold(
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            if (ready) {
                NavigationBar {
                    Tab.entries.forEachIndexed { i, t ->
                        NavigationBarItem(
                            selected = tab == i,
                            onClick = { tab = i },
                            icon = { Icon(t.icon, contentDescription = t.title) },
                            label = { Text(t.title, maxLines = 1) },
                            alwaysShowLabel = false,
                        )
                    }
                }
            }
        },
    ) { padding ->
        Column(Modifier.padding(padding).fillMaxSize()) {
            if (!ready || cfg == null) {
                ConnectScreen(state, ready) { permissionLauncher.launch(BLE_PERMISSIONS) }
            } else {
                if (status?.ring == true) RingBanner { vm.stopRing() }
                when (Tab.entries[tab]) {
                    Tab.CLOCK -> ClockScreen(vm, status, cfg)
                    Tab.ALARMS -> AlarmsScreen(vm, cfg)
                    Tab.TIMERS -> TimersScreen(vm, status)
                    Tab.INFO -> InfoScreen(vm, status, cfg)
                    Tab.SETTINGS -> SettingsScreen(vm, cfg)
                }
            }
        }
    }
}

@Composable
private fun ConnectScreen(state: ClockBle.State, ready: Boolean, onConnect: () -> Unit) {
    val vm: ClockViewModel = viewModel()
    val error by vm.ble.lastError.collectAsStateWithLifecycle()
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        Column(
            Modifier.padding(32.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text("VFD Clock", style = MaterialTheme.typography.headlineMedium)
            if (state == ClockBle.State.DISCONNECTED) {
                error?.let {
                    Text(it, color = MaterialTheme.colorScheme.error, textAlign = TextAlign.Center)
                }
                Button(onClick = onConnect) { Text("Подключиться к часам") }
            } else {
                CircularProgressIndicator()
                Text(
                    when {
                        ready -> "Читаю настройки…"
                        state == ClockBle.State.SCANNING -> "Ищу часы…"
                        state == ClockBle.State.PAIRING -> "Сопряжение: введите шесть цифр, которые показывают лампы"
                        else -> "Подключаюсь…"
                    },
                    textAlign = TextAlign.Center,
                )
            }
        }
    }
}

@Composable
private fun RingBanner(onStop: () -> Unit) {
    Card(
        Modifier.fillMaxWidth().padding(12.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer),
    ) {
        Row(
            Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Text("Часы звонят", style = MaterialTheme.typography.titleMedium)
            Button(onClick = onStop) { Text("Выключить") }
        }
    }
}
