package dev.ubisum.phonekey

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock

// One key check over GATT, shared by both variants (v0.6):
// connect -> discover -> wait for the nonce notification -> write
// HMAC(secret, nonce || trackerId).
//
// The phone no longer reads the nonce. The tracker pushes it once the link is
// encrypted and repeats it every 300 ms, so the phone's first request (the
// answer) always goes over an encrypted link. In v0.5 a read sent before
// encryption raced it: 77 % of first reads failed, and 13 of 276 checks at
// home hung until the tracker's 30 s limit (week 17.10-24.10).
//
// Each stage has a 2 s watchdog. A stage that does not end in 2 s is logged
// and the link is dropped, so a hung GATT operation costs 2 s instead of 30 s
// and the waiting connection is re-armed at once.
//
// Variant A connects with autoConnect = true (waits as long as needed);
// variant B connects directly after the system reported the tracker present.
//
// Threading: Android calls BluetoothGattCallback on a binder thread. Every
// callback only posts its work to the main thread, so all the state below is
// touched by the main thread alone.
@SuppressLint("MissingPermission")  // permissions are requested by the activity
class KeyGattClient(
    private val context: Context,
    private val tag: String,           // "A" or "B", prefix in the log
    private val onClosed: () -> Unit,  // after a disconnect; runs on the main thread
) {
    companion object {
        private var checks = 0  // across both variants and client instances

        private const val STAGE_LIMIT_MS = 2000L
        // After our disconnect(), the DISCONNECTED callback normally follows
        // within a few hundred ms. If it does not, the client is closed anyway.
        private const val DISCONNECT_LIMIT_MS = 2000L

        fun bondedTracker(context: Context): BluetoothDevice? {
            val address = Settings(context).trackerAddress
            if (address.isEmpty()) return null
            val adapter = context.getSystemService(BluetoothManager::class.java).adapter ?: return null
            return adapter.bondedDevices.firstOrNull { it.address == address }
        }
    }

    // What the client is waiting for on the current connection.
    private enum class Stage(val text: String) {
        Idle(""),
        Services("service discovery"),
        Nonce("nonce notification"),
        Response("response write result"),
        Done(""),          // the answer was accepted or refused
        Disconnecting(""), // our disconnect() was called
    }

    private val handler = Handler(Looper.getMainLooper())
    private val settings = Settings(context)
    private var gatt: BluetoothGatt? = null
    private var requestedAt = 0L   // elapsedRealtime of connectGatt
    private var connectedAt = 0L   // elapsedRealtime of the connection
    private var autoConnect = false
    private var number = 0
    private var stage = Stage.Idle
    private var nonces = 0         // notifications received on this connection

    private val stageWatchdog = Runnable { onStageTimeout() }
    private val disconnectWatchdog = Runnable { onDisconnectTimeout() }

    val isActive: Boolean get() = gatt != null

    fun connect(device: BluetoothDevice, autoConnect: Boolean) {
        close()
        this.autoConnect = autoConnect
        requestedAt = SystemClock.elapsedRealtime()
        stage = Stage.Idle
        gatt = device.connectGatt(context, autoConnect, callback, BluetoothDevice.TRANSPORT_LE)
    }

    fun close() {
        handler.removeCallbacks(stageWatchdog)
        handler.removeCallbacks(disconnectWatchdog)
        gatt?.close()
        gatt = null
        stage = Stage.Idle
    }

    private fun ms(): Long = SystemClock.elapsedRealtime() - connectedAt

    private fun log(message: String) = EventLog.log("$tag: #$number $message")

    // Starts waiting for the next stage; the previous stage's watchdog ends.
    private fun enter(next: Stage) {
        handler.removeCallbacks(stageWatchdog)
        stage = next
        if (next == Stage.Services || next == Stage.Nonce || next == Stage.Response) {
            handler.postDelayed(stageWatchdog, STAGE_LIMIT_MS)
        }
    }

    private fun onStageTimeout() {
        val g = gatt ?: return
        log("TIMEOUT waiting for ${stage.text} ($STAGE_LIMIT_MS ms, ${ms()} ms after connect), disconnecting")
        disconnect(g)
    }

    // Drops the link. The DISCONNECTED callback closes the client and re-arms;
    // if it does not come, disconnectWatchdog does the same.
    private fun disconnect(g: BluetoothGatt) {
        handler.removeCallbacks(stageWatchdog)
        if (stage == Stage.Disconnecting) return
        stage = Stage.Disconnecting
        g.disconnect()
        handler.postDelayed(disconnectWatchdog, DISCONNECT_LIMIT_MS)
    }

    private fun onDisconnectTimeout() {
        if (gatt == null) return
        log("no disconnect callback in $DISCONNECT_LIMIT_MS ms, closing")
        close()
        onClosed()
    }

    private fun onConnected(g: BluetoothGatt, status: Int) {
        if (g != gatt) return
        connectedAt = SystemClock.elapsedRealtime()
        number = ++checks
        nonces = 0
        // For a direct connection, the time since connectGatt is meaningful;
        // for autoConnect it is just how long we waited.
        val waited = if (autoConnect) "" else ", ${connectedAt - requestedAt} ms after connectGatt"
        log("connected, status=$status$waited")
        // A faster connection interval for the few exchanges that follow.
        g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
        enter(Stage.Services)
        if (!g.discoverServices()) {
            log("discoverServices failed to start")
            disconnect(g)
        }
    }

    private fun onDisconnected(g: BluetoothGatt, status: Int) {
        g.close()
        if (g != gatt) return  // a client already closed by the watchdog
        log("disconnected, status=$status")
        handler.removeCallbacks(stageWatchdog)
        handler.removeCallbacks(disconnectWatchdog)
        gatt = null
        stage = Stage.Idle
        onClosed()
    }

    private fun onServicesReady(g: BluetoothGatt, status: Int) {
        if (g != gatt || stage != Stage.Services) return
        if (status != BluetoothGatt.GATT_SUCCESS) {
            log("service discovery failed, status=$status")
            disconnect(g)
            return
        }
        val notify = g.getService(KeyProtocol.SERVICE_UUID)?.getCharacteristic(KeyProtocol.NONCE_NOTIFY_UUID)
        if (notify == null) {
            log("nonce notify characteristic not found (tracker older than v0.6?)")
            disconnect(g)
            return
        }
        // Local registration only: Android passes a notification to the app
        // only for a registered characteristic. Nothing is written to the
        // tracker, so nothing can race the encryption. The tracker repeats the
        // nonce, so one sent before this line is not lost.
        if (!g.setCharacteristicNotification(notify, true)) {
            log("setCharacteristicNotification failed")
            disconnect(g)
            return
        }
        log("services ready, ${ms()} ms after connect")
        enter(Stage.Nonce)
    }

    private fun onNonce(g: BluetoothGatt, value: ByteArray) {
        if (g != gatt) return
        ++nonces
        // Repeats that were already in the air when the answer left.
        if (stage != Stage.Nonce) return
        if (value.size != KeyProtocol.NONCE_LEN) {
            log("nonce of wrong length ${value.size}, waiting for the next one")
            return
        }
        val secret = settings.secret()
        val trackerId = settings.trackerId()
        if (secret == null || trackerId == null) {
            log("secret or trackerId not set")
            disconnect(g)
            return
        }
        val rc = g.getService(KeyProtocol.SERVICE_UUID)?.getCharacteristic(KeyProtocol.RESPONSE_UUID)
        if (rc == null) {
            log("response characteristic not found")
            disconnect(g)
            return
        }
        log("nonce received (notification $nonces), ${ms()} ms after connect")
        val response = KeyProtocol.response(secret, value, trackerId)
        enter(Stage.Response)
        val writeStarted = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            g.writeCharacteristic(rc, response, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) ==
                BluetoothGatt.GATT_SUCCESS
        } else {
            @Suppress("DEPRECATION")
            run {
                rc.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                rc.value = response
                g.writeCharacteristic(rc)
            }
        }
        if (!writeStarted) {
            log("response write failed to start")
            disconnect(g)
        }
    }

    private fun onWritten(g: BluetoothGatt, status: Int) {
        if (g != gatt || stage != Stage.Response) return
        enter(Stage.Done)
        when (status) {
            BluetoothGatt.GATT_SUCCESS -> log("KEY OK, ${ms()} ms after connect")
            KeyProtocol.ATT_ERR_KEY_BAD -> log("KEY BAD (wrong secret or trackerId?)")
            else -> log("response write failed, status=$status")
        }
        // The tracker disconnects by itself after a good key. After a bad
        // one, do not hold the link until the tracker's limit.
        if (status != BluetoothGatt.GATT_SUCCESS) disconnect(g)
    }

    private val callback = object : BluetoothGattCallback() {

        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            when (newState) {
                BluetoothProfile.STATE_CONNECTED -> handler.post { onConnected(g, status) }
                BluetoothProfile.STATE_DISCONNECTED -> handler.post { onDisconnected(g, status) }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            handler.post { onServicesReady(g, status) }
        }

        // Android 13+.
        override fun onCharacteristicChanged(
            g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray
        ) {
            if (c.uuid != KeyProtocol.NONCE_NOTIFY_UUID) return
            val copy = value.copyOf()
            handler.post { onNonce(g, copy) }
        }

        // Android 12 (minSdk 31) uses the old callback.
        @Deprecated("Android 12 only")
        @Suppress("DEPRECATION")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) return
            if (c.uuid != KeyProtocol.NONCE_NOTIFY_UUID) return
            // The value is read here: the next notification overwrites it.
            val copy = (c.value ?: ByteArray(0)).copyOf()
            handler.post { onNonce(g, copy) }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (c.uuid != KeyProtocol.RESPONSE_UUID) return
            handler.post { onWritten(g, status) }
        }
    }
}
