package dev.ubisum.phonekey

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

// Experiment row 3: after a phone reboot the key must work without opening
// the app. Also restarts the service after the app is reinstalled.
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        EventLog.init(context)
        EventLog.log("broadcast ${intent.action}")
        if (Settings(context).keyServiceEnabled) {
            try {
                KeyService.start(context)
            } catch (e: Exception) {
                // Android may refuse a foreground service start here; log it,
                // that is a result of the experiment too.
                EventLog.log("could not start the service: ${e.javaClass.simpleName}: ${e.message}")
            }
        }
    }
}
