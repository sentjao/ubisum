package dev.ubisum.phonekey

import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.bluetooth.BluetoothAdapter
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.os.IBinder
import android.os.PowerManager
import androidx.core.content.ContextCompat

// Variant A (prototype spec, section 3): a foreground service of type
// connectedDevice keeps connectGatt(autoConnect = true) to the bonded tracker.
// The Bluetooth stack connects by itself when it sees the tracker advertise;
// the app then proves the key (KeyGattClient).
@SuppressLint("MissingPermission")  // permissions are requested by the activity
class KeyService : Service() {

    companion object {
        private const val CHANNEL_ID = "key"
        private const val NOTIFICATION_ID = 1

        fun start(context: Context) {
            ContextCompat.startForegroundService(context, Intent(context, KeyService::class.java))
        }

        fun stop(context: Context) {
            context.stopService(Intent(context, KeyService::class.java))
        }
    }

    // After every check the waiting connection is armed again.
    private val client by lazy { KeyGattClient(this, "A") { arm() } }
    private var receiverRegistered = false
    private var started = false   // true once running as a foreground service

    // Bluetooth switched off and on (experiment row 4): re-arm when it is back.
    private val adapterReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when (intent.getIntExtra(BluetoothAdapter.EXTRA_STATE, -1)) {
                BluetoothAdapter.STATE_OFF -> {
                    EventLog.log("A: Bluetooth off")
                    client.close()
                }
                BluetoothAdapter.STATE_ON -> {
                    EventLog.log("A: Bluetooth on, re-arming")
                    arm()
                }
            }
        }
    }

    override fun onCreate() {
        super.onCreate()
        EventLog.init(this)
        try {
            startForeground(
                NOTIFICATION_ID, buildNotification(),
                ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            )
        } catch (e: Exception) {
            // E.g. no BLUETOOTH_CONNECT permission yet, or Android refused a
            // start from the background. Log it instead of crashing.
            EventLog.log("A: cannot start as foreground: ${e.javaClass.simpleName}: ${e.message}")
            stopSelf()
            return
        }
        // EXPORTED: sent by the Bluetooth process; protected broadcast.
        ContextCompat.registerReceiver(
            this, adapterReceiver, IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED),
            ContextCompat.RECEIVER_EXPORTED
        )
        receiverRegistered = true
        val power = getSystemService(PowerManager::class.java)
        val battery = if (power.isIgnoringBatteryOptimizations(packageName)) "unrestricted" else "optimized"
        EventLog.log("A: service started, battery=$battery")
        started = true
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (started && !client.isActive) arm()
        // Ask the system to restart the service if it kills the process.
        return START_STICKY
    }

    override fun onDestroy() {
        if (receiverRegistered) unregisterReceiver(adapterReceiver)
        started = false
        client.close()
        EventLog.log("A: service stopped")
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun arm() {
        if (!started) return
        val device = KeyGattClient.bondedTracker(this)
        if (device == null) {
            EventLog.log("A: no bonded tracker, pair first")
            return
        }
        // autoConnect = true: a background connection held by the Bluetooth
        // stack, with no time limit, resolved through the tracker's IRK.
        client.connect(device, autoConnect = true)
        EventLog.log("A: waiting for ${device.address} (autoConnect)")
    }

    private fun buildNotification(): Notification {
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "Phone key", NotificationManager.IMPORTANCE_LOW)
        )
        return Notification.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setContentTitle("Phone key (variant A)")
            .setContentText("Waiting for the tracker")
            .setOngoing(true)
            .build()
    }
}
