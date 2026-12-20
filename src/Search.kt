package local.mi.autoinput

enum class Port(val code: Int, val hw: Int, val label: String) {
    HDMI1(23, 5, "HDMI 1"), HDMI2(24, 6, "HDMI 2"), DP(29, 9, "DP");

    val inputId get() = "com.mediatek.tvinput/" +
        (if (this == DP) ".dp.DpInputService" else ".hdmi.HDMIInputService") + "/HW$hw"
}

data class Config(val order: List<Port> = Port.entries, val loss: Int = 3, val wait: Int = 20)
data class Reading(val current: Port, val signal: Boolean?, val connected: Set<Port>)

class Search(private val config: Config = Config()) {
    private var current: Port? = null
    private var origin: Port? = null
    private val tried = mutableSetOf<Port>()
    private var target: Port? = null
    private var requestedAt = 0L
    private var since: Long? = null
    private var played = false
    private var blocked = false
    private var previous = emptySet<Port>()
    private var last: Long? = null
    val waitingForChange get() = blocked && target == null
    val switching get() = target != null
    val countingDown get() = since != null && target == null
    var status = "等待输入源"
        private set

    fun stop(reason: String) {
        current = null
        target = null
        origin = null
        tried.clear()
        since = null
        played = false
        blocked = false
        last = null
        status = reason
    }

    fun failed(reason: String) {
        origin = null
        target = null
        blocked = true
        since = null
        status = reason
    }

    // 使用 elapsedRealtime 计时，未知样本不计入无信号时间。
    fun tick(now: Long, r: Reading?): Port? {
        if (r == null || last?.let { now - it > 2500 } == true) since = null
        last = now
        if (r == null) {
            if (target != null && now - requestedAt >= 6000) failed("无法确认切换")
            else status = "状态不明，暂停计时"
            return null
        }
        val here = r.current
        val added = (r.connected - previous).any { it in config.order && it != here }
        previous = r.connected
        if (target != null && here == current) {
            if (now - requestedAt >= 6000) failed("切换未生效，已停止")
            return null
        }
        if (here != current) {
            val expected = here == target
            if (!expected) {
                origin = null
                tried.clear()
            }
            blocked = expected && here == origin
            if (blocked) origin = null
            target = null
            current = here
            since = null
            played = false
        }
        if (here !in config.order) {
            status = "当前接口未启用"
            return null
        }
        if (r.signal == true) {
            blocked = false
            played = true
            since = null
            origin = null
            status = "有信号"
            return null
        }
        if (blocked && added) {
            blocked = false
            played = false
        }
        if (blocked) {
            status = "本轮结束，等待信号恢复或新接口接入"
            return null
        }
        val start = since ?: now.also { since = it }
        // 黑色遮罩先于提示出现，计入等待时间，但仅有遮罩时不能切换。
        if (r.signal == null) {
            status = "等待播放器确认无信号"
            return null
        }
        val left = (if (played) config.loss else config.wait) * 1000L - (now - start)
        if (left > 0) {
            status = "无信号，剩余 ${(left + 999) / 1000} 秒"
            return null
        }
        if (origin == null) {
            origin = here
            tried.clear()
        }
        tried += here
        val order = config.order
        val next = (1 until order.size).map { order[(order.indexOf(here) + it) % order.size] }
            .firstOrNull { it !in tried && it in r.connected } ?: origin!!
        if (next == here) {
            failed("没有其他已连接接口")
            return null
        }
        target = next
        requestedAt = now
        status = (if (next == origin) "返回 " else "尝试 ") + next.label
        return next
    }
}
