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

// One key check over GATT, shared by both variants:
// connect -> discover -> read Nonce -> write HMAC(secret, nonce || trackerId).
// Variant A connects with autoConnect = true (waits as long as needed);
// variant B connects directly after the system reported the tracker present.
@SuppressLint("MissingPermission")  // permissions are requested by the activity
class KeyGattClient(
    private val context: Context,
    private val tag: String,           // "A" or "B", prefix in the log
    private val onClosed: () -> Unit,  // after a disconnect; runs on the main thread
) {
    companion object {
        private var checks = 0  // across both variants and client instances

        // The phone may read the nonce before the link is encrypted (a race:
        // the services come from the cache at once, encryption takes ~150 ms).
        // The read then fails; Android has no "encrypted" callback for a client,
        // so the read is simply retried a little later.
        private const val MAX_NONCE_ATTEMPTS = 3
        private const val NONCE_RETRY_DELAY_MS = 300L
        // GATT_INSUFFICIENT_AUTHENTICATION, GATT_REQUEST_NOT_SUPPORTED (seen when
        // the read raced encryption), GATT_INSUFFICIENT_ENCRYPTION, GATT_ERROR.
        private val RETRYABLE_READ_STATUS = setOf(5, 6, 15, 133)

        fun bondedTracker(context: Context): BluetoothDevice? {
            val address = Settings(context).trackerAddress
            if (address.isEmpty()) return null
            val adapter = context.getSystemService(BluetoothManager::class.java).adapter ?: return null
            return adapter.bondedDevices.firstOrNull { it.address == address }
        }
    }

    private val handler = Handler(Looper.getMainLooper())
    private val settings = Settings(context)
    private var gatt: BluetoothGatt? = null
    private var requestedAt = 0L   // elapsedRealtime of connectGatt
    private var connectedAt = 0L   // elapsedRealtime of the connection
    private var autoConnect = false
    private var number = 0
    private var nonceAttempts = 0

    val isActive: Boolean get() = gatt != null

    fun connect(device: BluetoothDevice, autoConnect: Boolean) {
        close()
        this.autoConnect = autoConnect
        requestedAt = SystemClock.elapsedRealtime()
        gatt = device.connectGatt(context, autoConnect, callback, BluetoothDevice.TRANSPORT_LE)
    }

    fun close() {
        gatt?.close()
        gatt = null
    }

    private fun ms(): Long = SystemClock.elapsedRealtime() - connectedAt

    private fun log(message: String) = EventLog.log("$tag: #$number $message")

    private val callback = object : BluetoothGattCallback() {

        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                connectedAt = SystemClock.elapsedRealtime()
                number = ++checks
                nonceAttempts = 0
                // For a direct connection, the time since connectGatt is meaningful;
                // for autoConnect it is just how long we waited.
                val waited = if (autoConnect) "" else ", ${connectedAt - requestedAt} ms after connectGatt"
                log("connected, status=$status$waited")
                // A faster connection interval for the few exchanges that follow.
                g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
                if (!g.discoverServices()) log("discoverServices failed to start")
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                log("disconnected, status=$status")
                g.close()
                if (g == gatt) gatt = null
                handler.post { onClosed() }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                log("service discovery failed, status=$status")
                g.disconnect()
                return
            }
            readNonce(g)
        }

        // Android 13+.
        override fun onCharacteristicRead(
            g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int
        ) = onNonce(g, c, value, status)

        // Android 12 (minSdk 31) uses the old callback; on 13+ both are called.
        @Deprecated("Android 12 only")
        @Suppress("DEPRECATION")
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) onNonce(g, c, c.value ?: ByteArray(0), status)
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            when (status) {
                BluetoothGatt.GATT_SUCCESS -> log("KEY OK, ${ms()} ms after connect")
                KeyProtocol.ATT_ERR_KEY_BAD -> log("KEY BAD (wrong secret or trackerId?)")
                else -> log("response write failed, status=$status")
            }
            // The tracker disconnects by itself after a good key. After a bad
            // one, do not hold the link until the tracker's limit.
            if (status != BluetoothGatt.GATT_SUCCESS) g.disconnect()
        }
    }

    // Read requires encryption; a bonded phone encrypts by itself.
    private fun readNonce(g: BluetoothGatt) {
        if (g != gatt) return  // a retry for a connection that is already gone
        val nonce = g.getService(KeyProtocol.SERVICE_UUID)?.getCharacteristic(KeyProtocol.NONCE_UUID)
        if (nonce == null) {
            log("service not found")
            g.disconnect()
            return
        }
        ++nonceAttempts
        if (!g.readCharacteristic(nonce)) {
            log("nonce read failed to start, attempt $nonceAttempts")
            g.disconnect()
        }
    }

    private fun onNonce(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
        if (c.uuid != KeyProtocol.NONCE_UUID) return
        if (status != BluetoothGatt.GATT_SUCCESS || value.size != KeyProtocol.NONCE_LEN) {
            log("nonce read failed, status=$status, len=${value.size}, attempt $nonceAttempts")
            if (status in RETRYABLE_READ_STATUS && nonceAttempts < MAX_NONCE_ATTEMPTS) {
                handler.postDelayed({ readNonce(g) }, NONCE_RETRY_DELAY_MS)
            } else {
                // A dead end: free the link at once instead of holding it until
                // the tracker's 30 s limit; the waiting connection is re-armed.
                log("giving up, disconnecting")
                g.disconnect()
            }
            return
        }
        val secret = settings.secret()
        val trackerId = settings.trackerId()
        if (secret == null || trackerId == null) {
            log("secret or trackerId not set")
            g.disconnect()
            return
        }
        val response = KeyProtocol.response(secret, value, trackerId)
        val rc = g.getService(KeyProtocol.SERVICE_UUID)?.getCharacteristic(KeyProtocol.RESPONSE_UUID)
        if (rc == null) {
            log("response characteristic not found")
            g.disconnect()
            return
        }
        log("nonce read, ${ms()} ms after connect, attempt $nonceAttempts")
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
            g.disconnect()
        }
    }
}
