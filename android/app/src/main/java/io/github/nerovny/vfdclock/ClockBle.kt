package io.github.nerovny.vfdclock

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import androidx.core.content.ContextCompat
import androidx.core.content.IntentCompat
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeout
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.util.UUID
import java.util.concurrent.ConcurrentHashMap

/**
 * BLE link to the clock: a Nordic UART style service that carries one JSON document per line.
 * Every request gets an "id", the clock answers with the same "id".
 *
 * The caller must hold the Bluetooth runtime permissions before calling [connect].
 * All the Bluetooth work is done on the main thread.
 */
@SuppressLint("MissingPermission")
class ClockBle(private val context: Context) {

    enum class State { DISCONNECTED, SCANNING, PAIRING, CONNECTING, READY }

    val state = MutableStateFlow(State.DISCONNECTED)

    /** Why the last connection attempt failed or the link was lost. */
    val lastError = MutableStateFlow<String?>(null)

    private val main = Handler(Looper.getMainLooper())
    private val adapter get() = (context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter

    private var device: BluetoothDevice? = null
    private var gatt: BluetoothGatt? = null
    private var rxChar: BluetoothGattCharacteristic? = null
    private var mtu = 23
    private var servicesRequested = false
    private var bondReceiverRegistered = false

    private val writeQueue = ArrayDeque<ByteArray>()
    private var writing = false
    private val incoming = ByteArrayOutputStream()

    private val pending = ConcurrentHashMap<Int, CompletableDeferred<JSONObject>>()
    private val requestMutex = Mutex()
    private var nextId = 1

    // ------------------------------------------------------------------ public API

    fun connect() {
        if (state.value != State.DISCONNECTED) return
        lastError.value = null
        val bt = adapter
        val scanner = bt?.bluetoothLeScanner
        if (bt == null || !bt.isEnabled || scanner == null) {
            lastError.value = "Bluetooth выключен"
            return
        }
        state.value = State.SCANNING
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE)).build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanner.startScan(listOf(filter), settings, scanCallback)
        main.postDelayed(scanTimeout, SCAN_TIMEOUT_MS)
    }

    fun disconnect() = main.post { close(null) }

    /** Sends a command and waits for the answer. Throws [IOException] on any failure. */
    suspend fun request(command: JSONObject): JSONObject = requestMutex.withLock {
        if (state.value != State.READY) throw IOException("Часы не подключены")
        val id = nextId++
        val answer = CompletableDeferred<JSONObject>()
        pending[id] = answer
        command.put("id", id)
        val bytes = (command.toString() + "\n").toByteArray(Charsets.UTF_8)
        main.post { enqueue(bytes) }
        try {
            val res = try {
                withTimeout(REQUEST_TIMEOUT_MS) { answer.await() }
            } catch (e: kotlinx.coroutines.TimeoutCancellationException) {
                throw IOException("Часы не отвечают")
            }
            if (!res.optBoolean("ok")) throw IOException("Часы отклонили команду: ${res.optString("error")}")
            res
        } finally {
            pending.remove(id)
        }
    }

    // ------------------------------------------------------------------ scan

    private val scanTimeout = Runnable {
        if (state.value == State.SCANNING) close("Часы не найдены. Они включены и рядом?")
    }

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (state.value != State.SCANNING) return
            stopScan()
            onDeviceFound(result.device)
        }

        override fun onScanFailed(errorCode: Int) {
            main.post { close("Поиск не удался (код $errorCode)") }
        }
    }

    private fun stopScan() {
        main.removeCallbacks(scanTimeout)
        runCatching { adapter?.bluetoothLeScanner?.stopScan(scanCallback) }
    }

    // ------------------------------------------------------------------ pairing

    private fun onDeviceFound(found: BluetoothDevice) {
        device = found
        if (found.bondState == BluetoothDevice.BOND_BONDED) {
            openGatt()
            return
        }
        // Pair first: Android asks for the six digits that the clock shows on its tubes
        state.value = State.PAIRING
        ContextCompat.registerReceiver(
            context, bondReceiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED),
            ContextCompat.RECEIVER_EXPORTED,
        )
        bondReceiverRegistered = true
        if (!found.createBond()) close("Не удалось начать сопряжение")
    }

    private val bondReceiver = object : BroadcastReceiver() {
        override fun onReceive(ctx: Context, intent: Intent) {
            val changed = IntentCompat.getParcelableExtra(intent, BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
            if (changed?.address != device?.address || state.value != State.PAIRING) return
            when (intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.ERROR)) {
                BluetoothDevice.BOND_BONDED -> {
                    unregisterBondReceiver()
                    // Give the stack a moment, connecting right away often ends with status 133
                    main.postDelayed({ if (state.value == State.PAIRING) openGatt() }, 600)
                }
                BluetoothDevice.BOND_NONE -> close("Сопряжение не удалось. Проверьте код с ламп и попробуйте ещё раз")
            }
        }
    }

    private fun unregisterBondReceiver() {
        if (!bondReceiverRegistered) return
        bondReceiverRegistered = false
        runCatching { context.unregisterReceiver(bondReceiver) }
    }

    // ------------------------------------------------------------------ GATT

    private fun openGatt() {
        val target = device ?: return
        state.value = State.CONNECTING
        servicesRequested = false
        mtu = 23
        gatt = target.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
        main.postDelayed(connectTimeout, CONNECT_TIMEOUT_MS)
    }

    private val connectTimeout = Runnable {
        if (state.value == State.CONNECTING) close("Не удалось подключиться к часам")
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g != gatt) return@post
                if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                    if (!g.requestMtu(REQUESTED_MTU)) discover(g)
                } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                    val wasReady = state.value == State.READY
                    close(
                        if (wasReady) "Соединение с часами потеряно"
                        else "Не удалось подключиться (код $status). Если часы перепрошивали, " +
                            "удалите «$DEVICE_NAME» в настройках Bluetooth телефона"
                    )
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, status: Int) {
            main.post {
                if (g != gatt) return@post
                if (status == BluetoothGatt.GATT_SUCCESS) mtu = newMtu
                discover(g)
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g != gatt) return@post
                val service = g.getService(SERVICE)
                val tx = service?.getCharacteristic(TX)
                val rx = service?.getCharacteristic(RX)
                val cccd = tx?.getDescriptor(CCCD)
                if (tx == null || rx == null || cccd == null) {
                    close("Это устройство не похоже на VFD-часы")
                    return@post
                }
                rxChar = rx
                g.setCharacteristicNotification(tx, true)
                val enable = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                val started = if (Build.VERSION.SDK_INT >= 33) {
                    g.writeDescriptor(cccd, enable) == BluetoothStatusCodes.SUCCESS
                } else {
                    @Suppress("DEPRECATION")
                    cccd.setValue(enable)
                    @Suppress("DEPRECATION")
                    g.writeDescriptor(cccd)
                }
                if (!started) close("Не удалось включить уведомления")
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
            main.post {
                if (g != gatt) return@post
                if (status == BluetoothGatt.GATT_SUCCESS) {
                    main.removeCallbacks(connectTimeout)
                    state.value = State.READY
                } else {
                    close("Не удалось включить уведомления (код $status)")
                }
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post {
                if (g != gatt) return@post
                writing = false
                if (status != BluetoothGatt.GATT_SUCCESS) {
                    writeQueue.clear()
                    failPending("Ошибка записи (код $status)")
                } else {
                    pump()
                }
            }
        }

        // Android 13+
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            val copy = value.copyOf()
            main.post { if (g == gatt) onBytes(copy) }
        }

        // Android 12 and older
        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT >= 33) return
            @Suppress("DEPRECATION")
            val copy = c.value?.copyOf() ?: return
            main.post { if (g == gatt) onBytes(copy) }
        }
    }

    private fun discover(g: BluetoothGatt) {
        if (servicesRequested) return
        servicesRequested = true
        if (!g.discoverServices()) close("Не удалось прочитать сервисы часов")
    }

    // ------------------------------------------------------------------ data

    private fun enqueue(bytes: ByteArray) {
        if (state.value != State.READY) return
        val chunk = mtu - 3
        var pos = 0
        while (pos < bytes.size) {
            val end = minOf(pos + chunk, bytes.size)
            writeQueue.addLast(bytes.copyOfRange(pos, end))
            pos = end
        }
        pump()
    }

    private fun pump() {
        if (writing) return
        val g = gatt ?: return
        val c = rxChar ?: return
        val data = writeQueue.removeFirstOrNull() ?: return
        val type = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        val started = if (Build.VERSION.SDK_INT >= 33) {
            g.writeCharacteristic(c, data, type) == BluetoothStatusCodes.SUCCESS
        } else {
            c.writeType = type
            @Suppress("DEPRECATION")
            c.setValue(data)
            @Suppress("DEPRECATION")
            g.writeCharacteristic(c)
        }
        if (started) {
            writing = true
        } else {
            writeQueue.clear()
            failPending("Ошибка записи")
        }
    }

    private fun onBytes(bytes: ByteArray) {
        for (b in bytes) {
            if (b != '\n'.code.toByte()) {
                if (incoming.size() < MAX_LINE) incoming.write(b.toInt())
                continue
            }
            val line = incoming.toString("UTF-8")
            incoming.reset()
            val json = runCatching { JSONObject(line) }.getOrNull() ?: continue
            pending[json.optInt("id", -1)]?.complete(json)
        }
    }

    private fun failPending(message: String) {
        val error = IOException(message)
        pending.values.forEach { it.completeExceptionally(error) }
    }

    private fun close(error: String?) {
        if (state.value == State.SCANNING) stopScan()
        main.removeCallbacks(scanTimeout)
        main.removeCallbacks(connectTimeout)
        unregisterBondReceiver()
        gatt?.let {
            runCatching { it.disconnect() }
            runCatching { it.close() }
        }
        gatt = null
        rxChar = null
        writing = false
        writeQueue.clear()
        incoming.reset()
        failPending(error ?: "Отключено")
        if (error != null) lastError.value = error
        state.value = State.DISCONNECTED
    }

    companion object {
        const val DEVICE_NAME = "VFD-Clock"

        // Nordic UART Service
        val SERVICE: UUID = UUID.fromString("6E400001-B5A3-F393-E0A9-E50E24DCCA9E")
        val RX: UUID = UUID.fromString("6E400002-B5A3-F393-E0A9-E50E24DCCA9E")   // app -> clock
        val TX: UUID = UUID.fromString("6E400003-B5A3-F393-E0A9-E50E24DCCA9E")   // clock -> app
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        private const val REQUESTED_MTU = 247
        private const val MAX_LINE = 16384
        private const val SCAN_TIMEOUT_MS = 15_000L
        private const val CONNECT_TIMEOUT_MS = 20_000L
        private const val REQUEST_TIMEOUT_MS = 8_000L
    }
}
