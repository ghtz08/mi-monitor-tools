package local.mi.autoinput

import android.accessibilityservice.AccessibilityService
import android.content.Intent
import android.content.SharedPreferences
import android.view.accessibility.AccessibilityEvent

class PlayerEvents : AccessibilityService() {
    companion object {
        @Volatile var bound = false
            private set
        var manual = false
            set(value) {
                field = value
                connected?.refresh()
            }
        private var connected: PlayerEvents? = null
    }

    private var engine: InputEngine? = null
    private val changes = SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (key == "boot" || key == "enabled") refresh()
    }

    private fun active() = bound && prefs.getBoolean("enabled", false) &&
        (manual || prefs.getBoolean("boot", true))

    private fun refresh() {
        if (!active()) {
            engine?.close()
            engine = null
        } else if (engine == null) {
            stopService(Intent(this, Monitor::class.java))
            engine = InputEngine(this, monitoringAllowed = ::active)
            engine!!.start()
            record("系统已连接播放器窗口通知，监测开始")
        }
    }

    override fun onServiceConnected() {
        connected = this
        bound = true
        prefs.registerOnSharedPreferenceChangeListener(changes)
        refresh()
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {
        if (event?.packageName == PACKAGE && event.eventType == AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED)
            engine?.wake(false)
    }

    override fun onInterrupt() {}

    override fun onUnbind(intent: Intent?): Boolean {
        release()
        return super.onUnbind(intent)
    }

    private fun release() {
        if (connected !== this) return
        bound = false
        connected = null
        prefs.unregisterOnSharedPreferenceChangeListener(changes)
        engine?.close()
        engine = null
    }

    override fun onDestroy() {
        release()
        super.onDestroy()
    }
}
