package dev.ubisum.phonekey

import android.content.Context
import android.content.SharedPreferences

// Prototype settings. The secret is kept in plain SharedPreferences:
// acceptable for a throwaway experiment, not for the product.
class Settings(context: Context) {
    private val prefs: SharedPreferences =
        context.applicationContext.getSharedPreferences("phonekey", Context.MODE_PRIVATE)

    var secretHex: String
        get() = prefs.getString("secret", "") ?: ""
        set(v) = prefs.edit().putString("secret", v.trim().lowercase()).apply()

    var trackerIdHex: String
        get() = prefs.getString("trackerId", "") ?: ""
        set(v) = prefs.edit().putString("trackerId", v.trim().lowercase()).apply()

    // Identity address of the bonded tracker (stable, unlike its RPA).
    var trackerAddress: String
        get() = prefs.getString("address", "") ?: ""
        set(v) = prefs.edit().putString("address", v).apply()

    // Whether the key service should run (also restored after reboot).
    var keyServiceEnabled: Boolean
        get() = prefs.getBoolean("serviceEnabled", false)
        set(v) = prefs.edit().putBoolean("serviceEnabled", v).apply()

    // Variant B: Companion Device Manager association and observing.
    var associationId: Int
        get() = prefs.getInt("associationId", -1)
        set(v) = prefs.edit().putInt("associationId", v).apply()

    var observingEnabled: Boolean
        get() = prefs.getBoolean("observingEnabled", false)
        set(v) = prefs.edit().putBoolean("observingEnabled", v).apply()

    fun secret(): ByteArray? = KeyProtocol.parseHex(secretHex, KeyProtocol.SECRET_LEN)
    fun trackerId(): ByteArray? = KeyProtocol.parseHex(trackerIdHex, KeyProtocol.TRACKER_ID_LEN)
}
