package dev.ubisum.phonekey

import android.annotation.SuppressLint
import android.app.Activity
import android.companion.AssociationInfo
import android.companion.AssociationRequest
import android.companion.BluetoothLeDeviceFilter
import android.companion.CompanionDeviceManager
import android.companion.CompanionDeviceService
import android.companion.DevicePresenceEvent
import android.companion.ObservingDevicePresenceRequest
import android.content.Context
import android.content.IntentSender
import android.os.Build
import androidx.annotation.RequiresApi
import java.util.regex.Pattern

// Variant B (prototype spec, section 3): Companion Device Manager.
// The app is associated with the tracker once; the system then watches for it
// and wakes KeyCompanionService when it appears. No foreground service, no
// permanent notification.
//
// Android documentation for startObservingDevicePresence: a BLE device with a
// rotating address should use a resolvable private address and be bonded to
// the phone, so that the OS can resolve it. That is exactly our tracker.
object CompanionKey {

    // Android 16 (API 36) brought the association-id based presence API.
    private const val API_36 = 36

    fun supported(): Boolean = Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU

    private fun cdm(context: Context) = context.getSystemService(CompanionDeviceManager::class.java)

    // Shows the system dialog "allow the app to access phone-key-poc?".
    // The tracker must be in its pairing window ('pair'): only then does it
    // advertise its name, which the filter below looks for.
    fun associate(activity: Activity, onDone: () -> Unit = {}, launchDialog: (IntentSender) -> Unit) {
        if (!supported()) {
            EventLog.log("B: needs Android 13+")
            return
        }
        val filter = BluetoothLeDeviceFilter.Builder()
            .setNamePattern(Pattern.compile(Pattern.quote(KeyProtocol.PAIRING_NAME)))
            .build()
        val request = AssociationRequest.Builder()
            .addDeviceFilter(filter)
            .setSingleDevice(true)
            .build()
        EventLog.log("B: association requested")
        cdm(activity).associate(request, activity.mainExecutor, object : CompanionDeviceManager.Callback() {
            override fun onAssociationPending(intentSender: IntentSender) = launchDialog(intentSender)

            override fun onAssociationCreated(associationInfo: AssociationInfo) {
                Settings(activity).associationId = associationInfo.id
                EventLog.log("B: associated, id=${associationInfo.id}, address=${associationInfo.deviceMacAddress}")
                onDone()
            }

            override fun onFailure(error: CharSequence?) {
                EventLog.log("B: association failed: $error")
            }
        })
    }

    fun associationId(context: Context): Int? {
        if (!supported()) return null
        val saved = Settings(context).associationId
        return cdm(context).myAssociations.firstOrNull { it.id == saved }?.id
    }

    @SuppressLint("MissingPermission")  // REQUEST_OBSERVE_COMPANION_DEVICE_PRESENCE is a normal permission
    fun startObserving(context: Context): Boolean {
        val id = associationId(context)
        if (id == null) {
            EventLog.log("B: not associated")
            return false
        }
        return try {
            if (Build.VERSION.SDK_INT >= API_36) {
                cdm(context).startObservingDevicePresence(
                    ObservingDevicePresenceRequest.Builder().setAssociationId(id).build()
                )
            } else {
                @Suppress("DEPRECATION")
                cdm(context).startObservingDevicePresence(addressOf(context, id))
            }
            EventLog.log("B: observing presence, association $id")
            true
        } catch (e: Exception) {
            EventLog.log("B: cannot observe: ${e.javaClass.simpleName}: ${e.message}")
            false
        }
    }

    @SuppressLint("MissingPermission")
    fun stopObserving(context: Context) {
        val id = associationId(context) ?: return
        try {
            if (Build.VERSION.SDK_INT >= API_36) {
                cdm(context).stopObservingDevicePresence(
                    ObservingDevicePresenceRequest.Builder().setAssociationId(id).build()
                )
            } else {
                @Suppress("DEPRECATION")
                cdm(context).stopObservingDevicePresence(addressOf(context, id))
            }
            EventLog.log("B: stopped observing")
        } catch (e: Exception) {
            EventLog.log("B: cannot stop observing: ${e.javaClass.simpleName}: ${e.message}")
        }
    }

    private fun addressOf(context: Context, id: Int): String =
        cdm(context).myAssociations.first { it.id == id }.deviceMacAddress.toString().uppercase()
}

// Woken by the system when the associated tracker appears (variant B).
// Then a direct connection: the tracker is advertising right now.
@SuppressLint("MissingPermission")
class KeyCompanionService : CompanionDeviceService() {

    private var client: KeyGattClient? = null

    override fun onCreate() {
        super.onCreate()
        EventLog.init(this)
        EventLog.log("B: service created by the system")
    }

    override fun onDestroy() {
        client?.close()
        client = null
        EventLog.log("B: service destroyed")
        super.onDestroy()
    }

    // Android 16 and later: the presence event API.
    @RequiresApi(36)
    override fun onDevicePresenceEvent(event: DevicePresenceEvent) {
        when (event.event) {
            DevicePresenceEvent.EVENT_BLE_APPEARED -> appeared("presence event")
            DevicePresenceEvent.EVENT_BLE_DISAPPEARED -> EventLog.log("B: tracker disappeared")
            else -> EventLog.log("B: presence event ${event.event}")
        }
    }

    // Android 13-15. On 16 the system calls it too, together with the event above.
    @Deprecated("Replaced by onDevicePresenceEvent on Android 16")
    override fun onDeviceAppeared(associationInfo: AssociationInfo) {
        appeared("onDeviceAppeared")
    }

    @Deprecated("Replaced by onDevicePresenceEvent on Android 16")
    override fun onDeviceDisappeared(associationInfo: AssociationInfo) {
        if (Build.VERSION.SDK_INT < 36) EventLog.log("B: tracker disappeared")
    }

    private fun appeared(via: String) {
        // Both callbacks may arrive for one appearance: start one check only.
        if (client?.isActive == true) return
        EventLog.log("B: tracker appeared ($via)")
        val device = KeyGattClient.bondedTracker(this)
        if (device == null) {
            EventLog.log("B: no bonded tracker, pair first")
            return
        }
        val c = KeyGattClient(this, "B") { client = null }
        client = c
        c.connect(device, autoConnect = false)
    }
}
