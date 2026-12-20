package local.mi.autoinput

import android.app.*
import android.content.*
import android.media.tv.TvInputManager
import android.os.*
import android.provider.Settings
import android.util.Log
import java.util.concurrent.*
import java.text.SimpleDateFormat
import java.util.Date

const val PACKAGE = "com.xiaomi.mitv.tvplayer"
val Context.prefs get() = getSharedPreferences("input", Context.MODE_PRIVATE)
fun Context.config(): Config {
    val order = prefs.getString("order", null)?.split(",")?.mapNotNull { key ->
        Port.entries.find { it.name == key }
    }?.distinct()?.takeIf { it.isNotEmpty() } ?: Port.entries
    return Config(order, prefs.getInt("loss", 3), prefs.getInt("wait", 20))
}

fun Context.record(message: String) {
    val line = SimpleDateFormat("MM-dd HH:mm:ss", java.util.Locale.ROOT).format(Date()) + " " + message
    Log.i("MiAutoInput", line)
    val lines = (line + "\n" + prefs.getString("events", "")).lines().take(30)
    prefs.edit().putString("events", lines.joinToString("\n")).apply()
}

class Boot : BroadcastReceiver() {
    override fun onReceive(c: Context, intent: Intent) {
        if (!PlayerEvents.bound && intent.action == Intent.ACTION_BOOT_COMPLETED && c.prefs.getBoolean("boot", true)
            && c.prefs.getBoolean("enabled", false)) {
            runCatching { c.startForegroundService(Intent(c, Monitor::class.java)) }
                .onFailure { c.record("自启失败 ${it.javaClass.simpleName}") }
        }
    }
}

open class Monitor : Service() {
    protected open val trial = false
    protected open fun onRead(size: Int, millis: Long) {}
    protected open fun monitoringAllowed() = trial != prefs.getBoolean("enabled", false)
    protected open fun switchesAllowed() = true
    private var engine: InputEngine? = null
    override fun onBind(intent: Intent?) = null

    override fun onCreate() {
        super.onCreate()
        val notifications = getSystemService(NotificationManager::class.java)!!
        notifications.createNotificationChannel(NotificationChannel("monitor", "输入源监测",
            NotificationManager.IMPORTANCE_LOW))
        val open = PendingIntent.getActivity(this, 0, Intent(this, Main::class.java), PendingIntent.FLAG_IMMUTABLE)
        startForeground(1, Notification.Builder(this, "monitor")
            .setSmallIcon(android.R.drawable.ic_menu_view).setContentTitle("输入源助手")
            .setContentText("正在监测，打开设置可停用").setContentIntent(open).setOngoing(true).build())
        if (!trial && PlayerEvents.bound) {
            stopSelf()
            return
        }
        engine = InputEngine(this, trial, ::onRead, ::monitoringAllowed, ::switchesAllowed, { stopSelf() })
        engine!!.start()
    }

    override fun onDestroy() {
        engine?.close()
        super.onDestroy()
    }
}

internal class InputEngine(
    context: Context,
    private val trial: Boolean = false,
    private val onRead: (Int, Long) -> Unit = { _, _ -> },
    private val monitoringAllowed: () -> Boolean,
    private val switchesAllowed: () -> Boolean = { true },
    private val stopSelf: () -> Unit = {}
) : ContextWrapper(context), AutoCloseable {
    private var attempted = false
    private val loop = ScheduledThreadPoolExecutor(1).apply { removeOnCancelPolicy = true }
    private val cadence = Cadence()
    private var pending: ScheduledFuture<*>? = null
    private val tv by lazy { getSystemService(TvInputManager::class.java) }
    private val preferencesChanged = SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (!trial && key != "events") wake(true)
    }
    private val changes = object : TvInputManager.TvInputCallback() {
        override fun onInputAdded(inputId: String) = changed(inputId)
        override fun onInputRemoved(inputId: String) = changed(inputId)
        override fun onInputStateChanged(inputId: String, state: Int) = changed(inputId)
        private fun changed(id: String) {
            if (Port.entries.any { it.inputId == id }) wake(false)
        }
    }
    private val screen = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            if (intent.action == Intent.ACTION_SCREEN_OFF || intent.action == Intent.ACTION_SCREEN_ON) {
                wake(true)
            }
        }
    }
    private val inputs by lazy { Inputs(this, onRead) }
    private lateinit var search: Search
    private lateinit var options: Config
    private val power by lazy { getSystemService(PowerManager::class.java)!! }
    private var previous = ""
    @Volatile private var stopped = false

    fun start() {
        options = if (trial) Config() else config()
        search = Search(options)
        if (trial) loop.schedule({ stopSelf() }, 32, TimeUnit.SECONDS)
        prefs.registerOnSharedPreferenceChangeListener(preferencesChanged)
        registerReceiver(screen, IntentFilter().apply {
            addAction(Intent.ACTION_SCREEN_ON)
            addAction(Intent.ACTION_SCREEN_OFF)
        }, RECEIVER_NOT_EXPORTED)
        runCatching { tv?.registerCallback(changes, Handler(mainLooper)) }
            .onFailure { record("接口通知不可用，使用定期复查") }
        wake(true)
    }

    // 主线程接收系统事件，仅工作线程操作搜索状态。
    fun wake(reset: Boolean) {
        if (stopped) return
        loop.execute {
            pending?.cancel(false)
            cadence.invalidate()
            if (reset) {
                if (!trial) options = config()
                search = Search(options)
            }
            if (power.isInteractive) schedule(0)
        }
    }

    private fun schedule(delay: Long) {
        if (stopped) return
        pending = loop.schedule(task@{
            if (stopped || !power.isInteractive) return@task
            val start = SystemClock.elapsedRealtime()
            try {
                poll()
            } catch (e: Exception) {
                if (!stopped) {
                    cadence.invalidate()
                    search.tick(SystemClock.elapsedRealtime(), null)
                    report("读取失败 ${e.message?.take(70)}")
                }
            }
            if (!stopped && power.isInteractive) schedule(cadence.after(SystemClock.elapsedRealtime() - start))
        }, delay, TimeUnit.MILLISECONDS)
    }

    private fun report(s: String) {
        if (previous != s) {
            previous = s
            record(s)
        }
    }

    private fun poll() {
        if (trial && attempted || !monitoringAllowed()) {
            stopSelf()
            return
        }
        val cached = cadence.candidate(SystemClock.elapsedRealtime())
        if (cached != null && inputs.stillPlaying(cached.current)) {
            // 仅延续已确认的正常状态，此处不会触发切换。
            search.tick(SystemClock.elapsedRealtime(), cached)
            return
        }
        cadence.invalidate()
        val active = if (power.isInteractive) inputs.front() else false
        if (active == false) {
            if (trial) stopSelf()
            cadence.idle()
            search.stop("屏幕关闭或已退出播放器")
            report(search.status)
            return
        }
        check(active == true) { "前台未知，请检查 DUMP 和使用情况授权" }
        val r = inputs.sample(options)
        if (trial && r.current != Port.DP) {
            stopSelf()
            return
        }
        val now = SystemClock.elapsedRealtime()
        val next = search.tick(now, r)
        if (!search.switching) cadence.verified(now, r, search.waitingForChange)
        val message = if (search.countingDown && r.signal == false) "无信号，等待确认" else search.status
        val summary = "${r.current.label} · $message · 已接 ${r.connected.joinToString { it.label }}"
        if (next == null) {
            report(summary)
            return
        }
        if (!switchesAllowed()) return
        try {
            if (trial) {
                attempted = true
                check(next == Port.HDMI1)
            }
            check(inputs.sample(options) == r && power.isInteractive && inputs.front() == true) { "切换前状态变化" }
            check(!stopped && monitoringAllowed() && (trial || options == config())) { "配置已变" }
            val intent = Intent("$PACKAGE.EXTSRC_PLAY").setClassName(PACKAGE, "$PACKAGE.ExternalSourceActivity")
                .putExtra("input", next.code).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            report(summary)
            startActivity(intent)
        } catch (e: Exception) {
            search.failed("切换取消")
            report("切换失败 ${e.javaClass.simpleName} ${e.message?.take(50)}")
        }
    }

    override fun close() {
        stopped = true
        prefs.unregisterOnSharedPreferenceChangeListener(preferencesChanged)
        unregisterReceiver(screen)
        runCatching { tv?.unregisterCallback(changes) }
        loop.shutdownNow()
        inputs.close()

    }
}

class Inputs(private val context: Context, private val onRead: ((Int, Long) -> Unit)? = null) : AutoCloseable {
    private val reader = Executors.newSingleThreadExecutor()
    private val tv by lazy { context.getSystemService(TvInputManager::class.java) }
    override fun close() { reader.shutdownNow() }

    // 以应用身份执行固定的只读命令。
    private fun read(vararg args: String): String {
        val start = SystemClock.elapsedRealtime()
        val p = ProcessBuilder(*args).redirectErrorStream(true).start()
        try {
            val output = reader.submit<String> { p.inputStream.bufferedReader().use { it.readText() } }
            val text = output.get(2, TimeUnit.SECONDS)
            check(p.waitFor(250, TimeUnit.MILLISECONDS) && p.exitValue() == 0) { args.first() }
            onRead?.invoke(text.length, SystemClock.elapsedRealtime() - start)
            return text.trim()
        } finally {
            p.destroyForcibly()
        }
    }

    fun front() = Parser.foreground(read("/system/bin/dumpsys", "-t", "1", "activity", "activities"))
    private fun playerDump() = read("/system/bin/dumpsys", "-t", "1", "activity",
        "com.xiaomi.mitv.tvplayer/.ExternalSourceActivity")
    private fun player() = Player.parse(playerDump())

    fun stillPlaying(expected: Port): Boolean {
        if (source() != expected.code) return false
        val text = playerDump()
        return Player.resumed(text) && Player.parse(text)?.showingVideo == true && source() == expected.code
    }

    private fun source() = Settings.System.getString(context.contentResolver, "current_source_for_tvplayer")?.toIntOrNull()

    fun sample(options: Config): Reading {
        val before = source()
        val panel = player() ?: error("无法读取播放器控件")
        val dump = read("/system/bin/dumpsys", "-t", "1", "tv_input")
        val here = Parser.session(dump) ?: error("无法确认唯一播放会话，请检查 DUMP 授权")
        val connected = Port.entries.filter { port ->
            val state = runCatching { tv?.getInputState(port.inputId) }.getOrNull()
            val result = Parser.connection(dump, port, state)
            if (port in options.order && port != here && result == null) error("${port.label} 连接状态不明")
            result == true
        }.toSet()
        val signal = panel.sampledSignal(player())
        check(before == here.code && before == source()) { "输入源正在变化" }
        return Reading(here, signal, connected)
    }


    fun diagnose(): String {
        fun attempt(block: () -> Any?) = runCatching { block()?.toString() ?: "unknown" }
            .getOrElse { it.javaClass.simpleName + " " + it.message?.take(70) }
        return "foreground=" + attempt { front() } + " source=" + attempt { source() } +
            " ui=" + attempt { player() } +
            " ports=" + Port.entries.joinToString { p -> attempt { tv?.getInputState(p.inputId) } } +
            " sample=" + attempt { sample(Config()) }
    }
}

// 供 ADB 显式调用的只读诊断，不切换接口或修改设置。
class Diagnose : BroadcastReceiver() {
    override fun onReceive(c: Context, intent: Intent) {
        if (intent.action != "local.mi.autoinput.CHECK") return
        val ordered = isOrderedBroadcast
        val pending = goAsync()
        Thread {
            try {
                val result = Inputs(c).use { it.diagnose() }
                Log.i("MiAutoInput", result)
                if (ordered) pending.resultData = result
            } finally {
                pending.finish()
            }
        }.start()
    }
}
