package dev.ubisum.phonekey

import java.util.UUID
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

// Must match the tracker: firmware/prototypes/phone-key/main/KeyCheck.cpp.
object KeyProtocol {
    val SERVICE_UUID: UUID = UUID.fromString("a144dffb-9535-4b9c-a60c-be34e2cdbb50")
    // Readable nonce (v0.5). The tracker keeps it; v0.6 does not read it.
    val NONCE_UUID: UUID = UUID.fromString("15b39ab7-8ad5-4f23-a739-866410bb09fe")
    // Nonce pushed by the tracker as a notification once the link is encrypted (v0.6).
    val NONCE_NOTIFY_UUID: UUID = UUID.fromString("91176494-8f4d-4c86-a4a6-d3f1daf52e25")
    val RESPONSE_UUID: UUID = UUID.fromString("9f8f431e-424e-4bc6-983f-ee3800018e28")

    // Name the tracker advertises only in its pairing window ("pair").
    const val PAIRING_NAME = "phone-key-poc"

    const val SECRET_LEN = 32
    const val TRACKER_ID_LEN = 6
    const val NONCE_LEN = 16

    // Tracker answers a bad HMAC with this ATT application error.
    const val ATT_ERR_KEY_BAD = 0x80

    // HMAC-SHA256(phoneKey, nonce || trackerId), HLD 10.4.
    fun response(secret: ByteArray, nonce: ByteArray, trackerId: ByteArray): ByteArray {
        val mac = Mac.getInstance("HmacSHA256")
        mac.init(SecretKeySpec(secret, "HmacSHA256"))
        mac.update(nonce)
        mac.update(trackerId)
        return mac.doFinal()
    }

    // Hex string as printed by the tracker ("info"); null if malformed.
    fun parseHex(text: String, expectedLen: Int): ByteArray? {
        val s = text.trim().lowercase()
        if (s.length != expectedLen * 2) return null
        return try {
            ByteArray(expectedLen) { i -> s.substring(2 * i, 2 * i + 2).toInt(16).toByte() }
        } catch (_: NumberFormatException) {
            null
        }
    }
}
