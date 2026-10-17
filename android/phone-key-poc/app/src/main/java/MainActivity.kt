package dev.ubisum.phonekey

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat

@SuppressLint("MissingPermission")  // permissions are requested in onCreate
class MainActivity : ComponentActivity() {

    private lateinit var settings: Settings
    private val handler = Handler(Looper.getMainLooper())

    // UI state that changes outside Compose (bonding, battery mode).
    private var trackerAddress by mutableStateOf("")
    private var pairingStatus by mutableStateOf("")
    private var batteryMode by mutableStateOf("")
    private var serviceOn by mutableStateOf(false)      // variant A running
    private var observingOn by mutableStateOf(false)    // variant B observing
    private var association by mutableStateOf("")      // variant B status line

    // System dialog of Companion Device Manager (variant B).
    private val associationLauncher =
        registerForActivityResult(ActivityResultContracts.StartIntentSenderForResult()) { result ->
            if (result.resultCode != RESULT_OK) EventLog.log("B: association dialog cancelled")
            refreshAssociation()
        }

    private fun refreshAssociation() {
        val id = CompanionKey.associationId(this)
        association = when {
            !CompanionKey.supported() -> "Needs Android 13+"
            id == null -> "Not associated"
            else -> "Associated, id $id"
        }
    }

    private fun setVariantA(on: Boolean) {
        if (on && observingOn) setVariantB(false)  // one variant at a time
        serviceOn = on
        settings.keyServiceEnabled = on
        if (on) KeyService.start(this) else KeyService.stop(this)
    }

    private fun setVariantB(on: Boolean) {
        if (on && serviceOn) setVariantA(false)    // one variant at a time
        if (on) {
            if (!CompanionKey.startObserving(this)) return
        } else {
            CompanionKey.stopObserving(this)
        }
        observingOn = on
        settings.observingEnabled = on
    }

    private val permissions = buildList {
        add(Manifest.permission.BLUETOOTH_SCAN)
        add(Manifest.permission.BLUETOOTH_CONNECT)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) add(Manifest.permission.POST_NOTIFICATIONS)
    }.toTypedArray()

    private val permissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { result ->
            val denied = result.filterValues { !it }.keys
            if (denied.isNotEmpty()) EventLog.log("permissions denied: $denied")
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        EventLog.init(this)
        settings = Settings(this)
        trackerAddress = settings.trackerAddress
        serviceOn = settings.keyServiceEnabled
        observingOn = settings.observingEnabled
        permissionLauncher.launch(permissions)
        // EXPORTED: Bluetooth broadcasts come from the Bluetooth process, not
        // from the system uid, so a NOT_EXPORTED receiver may miss them.
        // Safe: these broadcasts are protected, other apps cannot send them.
        ContextCompat.registerReceiver(
            this, bondReceiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED),
            ContextCompat.RECEIVER_EXPORTED
        )
        setContent {
            MaterialTheme {
                Surface(Modifier.fillMaxSize()) { Screen() }
            }
        }
    }

    override fun onResume() {
        super.onResume()
        // The user may have changed the battery mode in system settings.
        val power = getSystemService(PowerManager::class.java)
        batteryMode = if (power.isIgnoringBatteryOptimizations(packageName)) "Unrestricted" else "Optimized"
        adoptBondedTracker()
        refreshAssociation()
    }

    // Fallback if the bond broadcast was missed: take the tracker from the
    // phone's list of bonded devices.
    private fun adoptBondedTracker() {
        if (!hasPermissions()) return
        val adapter = getSystemService(BluetoothManager::class.java).adapter ?: return
        val saved = settings.trackerAddress
        if (saved.isNotEmpty() && adapter.bondedDevices.any { it.address == saved }) return
        val bonded = adapter.bondedDevices.firstOrNull { it.name == KeyProtocol.PAIRING_NAME }
        if (bonded == null) {
            if (saved.isNotEmpty()) {
                // The bond was removed in the phone's Bluetooth settings.
                settings.trackerAddress = ""
                trackerAddress = ""
                EventLog.log("pair: bond for $saved is gone")
            }
            return
        }
        settings.trackerAddress = bonded.address
        trackerAddress = bonded.address
        EventLog.log("pair: found bonded tracker ${bonded.address}")
        if (settings.keyServiceEnabled) KeyService.start(this)
    }

    override fun onDestroy() {
        stopScan()
        unregisterReceiver(bondReceiver)
        super.onDestroy()
    }

    private fun hasPermissions(): Boolean = listOf(
        Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT
    ).all { ContextCompat.checkSelfPermission(this, it) == PackageManager.PERMISSION_GRANTED }

    // ------------------------------------------------------------------
    // Pairing: find the tracker in its pairing window, then bond.

    private val scanner get() = getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner
    private var scanning = false

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (!scanning) return
            stopScan()
            val device = result.device
            pairingStatus = "Found, bonding... Confirm the pairing dialog."
            EventLog.log("pair: found ${device.address}, rssi ${result.rssi}, bonding")
            if (!device.createBond()) {
                pairingStatus = "Bonding failed to start"
                EventLog.log("pair: createBond failed to start")
            }
        }

        override fun onScanFailed(errorCode: Int) {
            if (errorCode == SCAN_FAILED_ALREADY_STARTED) return  // the first scan is still running
            scanning = false
            pairingStatus = "Scan failed, error $errorCode"
            EventLog.log("pair: scan failed, error $errorCode")
        }
    }

    private fun startPairing() {
        if (scanning) return  // already searching; a second press must not break it
        if (!hasPermissions()) {
            pairingStatus = "Grant Bluetooth permissions first"
            permissionLauncher.launch(permissions)
            return
        }
        val s = scanner
        if (s == null) {
            pairingStatus = "Bluetooth is off"
            return
        }
        val filter = ScanFilter.Builder().setDeviceName(KeyProtocol.PAIRING_NAME).build()
        val scanSettings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanning = true
        s.startScan(listOf(filter), scanSettings, scanCallback)
        pairingStatus = "Searching... Type 'pair' on the tracker."
        EventLog.log("pair: scanning for '${KeyProtocol.PAIRING_NAME}'")
        handler.postDelayed({
            if (scanning) {
                stopScan()
                pairingStatus = "Not found in 30 s"
                EventLog.log("pair: not found")
            }
        }, 30_000)
    }

    private fun stopScan() {
        if (!scanning) return
        scanning = false
        scanner?.stopScan(scanCallback)
    }

    private val bondReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            val state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, -1)
            val device: BluetoothDevice? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
            } else {
                @Suppress("DEPRECATION") intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
            }
            when (state) {
                BluetoothDevice.BOND_BONDED -> onBonded(device)
                BluetoothDevice.BOND_NONE -> if (pairingStatus.startsWith("Found")) {
                    pairingStatus = "Bonding failed"
                    EventLog.log("pair: bonding failed (${device?.address})")
                }
            }
        }
    }

    private fun onBonded(device: BluetoothDevice?) {
        // After bonding the stack knows the tracker by its identity address
        // (resolved via the IRK). Take it from the bonded list.
        val adapter = getSystemService(BluetoothManager::class.java).adapter ?: return
        val bonded = adapter.bondedDevices.firstOrNull { it.address == device?.address }
            ?: adapter.bondedDevices.firstOrNull { it.name == KeyProtocol.PAIRING_NAME }
        if (bonded == null) {
            pairingStatus = "Bonded, but the tracker is not in the bonded list"
            EventLog.log("pair: bonded ${device?.address}, not found in the bonded list")
            return
        }
        settings.trackerAddress = bonded.address
        trackerAddress = bonded.address
        pairingStatus = "Paired"
        EventLog.log("pair: bonded, identity address ${bonded.address}")
        // If the key service is already on, let it pick up the new bond now.
        if (settings.keyServiceEnabled) KeyService.start(this)
    }

    // ------------------------------------------------------------------
    // UI

    @Composable
    private fun Screen() {
        val log by EventLog.flow.collectAsState()
        var trackerId by remember { mutableStateOf(settings.trackerIdHex) }
        var secret by remember { mutableStateOf(settings.secretHex) }
        var saved by remember { mutableStateOf("") }

        Column(
            Modifier
                .fillMaxSize()
                .safeDrawingPadding()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text("Phone key POC v${BuildInfo.VERSION}", style = MaterialTheme.typography.titleLarge)

            Section("1. Tracker data (from 'info' on the tracker)")
            OutlinedTextField(trackerId, { trackerId = it }, Modifier.fillMaxWidth(),
                label = { Text("trackerId, 12 hex") }, singleLine = true)
            OutlinedTextField(secret, { secret = it }, Modifier.fillMaxWidth(),
                label = { Text("secret, 64 hex") }, singleLine = true)
            Row(verticalAlignment = Alignment.CenterVertically) {
                Button(onClick = {
                    val idOk = KeyProtocol.parseHex(trackerId, KeyProtocol.TRACKER_ID_LEN) != null
                    val secretOk = KeyProtocol.parseHex(secret, KeyProtocol.SECRET_LEN) != null
                    if (idOk && secretOk) {
                        settings.trackerIdHex = trackerId
                        settings.secretHex = secret
                        saved = "Saved"
                        EventLog.log("settings saved")
                    } else {
                        saved = "Check lengths: 12 and 64 hex characters"
                    }
                }) { Text("Save") }
                Text(saved, Modifier.padding(start = 12.dp))
            }

            Section("2. Pairing")
            Text(if (trackerAddress.isEmpty()) "Not paired" else "Paired with $trackerAddress")
            Button(onClick = { startPairing() }) { Text("Find tracker and pair") }
            if (pairingStatus.isNotEmpty()) Text(pairingStatus)
            Text(
                "To pair again: remove the tracker in the phone's Bluetooth settings " +
                    "AND type 'forget' on the tracker.",
                style = MaterialTheme.typography.bodySmall
            )

            Section("3A. Key: variant A (foreground service + autoConnect)")
            Row(verticalAlignment = Alignment.CenterVertically) {
                Switch(checked = serviceOn, onCheckedChange = { on ->
                    if (on && !hasPermissions()) {
                        EventLog.log("grant Bluetooth permissions first")
                        permissionLauncher.launch(permissions)
                        return@Switch
                    }
                    setVariantA(on)
                })
                Text(if (serviceOn) "Running" else "Stopped", Modifier.padding(start = 12.dp))
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Battery: $batteryMode")
                OutlinedButton(
                    onClick = {
                        // Samsung shows Battery > Unrestricted / Optimized on this page.
                        startActivity(
                            Intent(android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS)
                                .setData(Uri.parse("package:$packageName"))
                        )
                    },
                    Modifier.padding(start = 12.dp)
                ) { Text("App settings") }
            }

            Section("3B. Key: variant B (Companion Device Manager)")
            Text(association)
            Button(onClick = {
                CompanionKey.associate(this@MainActivity, onDone = { refreshAssociation() }) { sender ->
                    associationLauncher.launch(IntentSenderRequest.Builder(sender).build())
                }
            }) { Text("Associate") }
            Text(
                "Before 'Associate': turn variant A off and type 'pair' on the tracker. " +
                    "Then pick phone-key-poc in the system dialog.",
                style = MaterialTheme.typography.bodySmall
            )
            Row(verticalAlignment = Alignment.CenterVertically) {
                Switch(checked = observingOn, onCheckedChange = { on -> setVariantB(on) })
                Text(if (observingOn) "Observing presence" else "Not observing",
                    Modifier.padding(start = 12.dp))
            }
            Text("Only one variant runs at a time: switching one on turns the other off.",
                style = MaterialTheme.typography.bodySmall)

            Section("4. Log")
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = {
                    val send = Intent(Intent.ACTION_SEND)
                        .setType("text/plain")
                        .putExtra(Intent.EXTRA_TEXT, EventLog.text())
                    startActivity(Intent.createChooser(send, "Share log"))
                }) { Text("Share") }
                OutlinedButton(onClick = { EventLog.clear() }) { Text("Clear") }
            }
            // Newest first, last 200 lines.
            Text(
                log.takeLast(200).reversed().joinToString("\n"),
                fontFamily = FontFamily.Monospace,
                fontSize = 11.sp
            )
        }
    }

    @Composable
    private fun Section(title: String) {
        HorizontalDivider(Modifier.padding(top = 8.dp))
        Text(title, style = MaterialTheme.typography.titleMedium)
    }
}
