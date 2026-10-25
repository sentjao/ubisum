package dev.ubisum.phonekey

import android.content.Context
import android.os.SystemClock
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

// Phone-side log: when the system woke us, when we connected, errors.
// Kept in a file so it survives the process being killed by the system.
object EventLog {
    private const val MAX_LINES = 2000
    private val time = SimpleDateFormat("MM-dd HH:mm:ss.SSS", Locale.US)

    private var file: File? = null
    private val lines = ArrayDeque<String>()
    private val _flow = MutableStateFlow<List<String>>(emptyList())
    val flow: StateFlow<List<String>> = _flow

    @Synchronized
    fun init(context: Context) {
        if (file != null) return
        val f = File(context.applicationContext.filesDir, "log.txt")
        file = f
        if (f.exists()) f.readLines().takeLast(MAX_LINES).forEach { lines.addLast(it) }
        // A new process: the first line after a gap shows the system killed
        // and restarted us, or that the app was just opened.
        add("process started, v${BuildInfo.VERSION}, uptime ${SystemClock.elapsedRealtime() / 1000} s")
    }

    fun log(message: String) = add(message)

    @Synchronized
    fun clear() {
        lines.clear()
        file?.writeText("")
        _flow.value = emptyList()
    }

    @Synchronized
    fun text(): String = lines.joinToString("\n")

    @Synchronized
    private fun add(message: String) {
        val line = "${time.format(Date())}  $message"
        lines.addLast(line)
        while (lines.size > MAX_LINES) lines.removeFirst()
        file?.appendText(line + "\n")
        _flow.value = lines.toList()
    }
}

object BuildInfo {
    // Bumped by hand on every change, like the tracker's version.
    const val VERSION = "0.6"
}
