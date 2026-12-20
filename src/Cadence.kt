package local.mi.autoinput

/** Only a confirmed, stable playing session can use the short path. */
class Cadence {
    private var playing: Reading? = null
    private var verifiedAt = 0L
    var delayMs = ACTIVE
        private set

    fun invalidate() {
        playing = null
        delayMs = ACTIVE
    }

    fun idle() {
        playing = null
        delayMs = IDLE
    }

    fun verified(now: Long, reading: Reading, waiting: Boolean) {
        playing = reading.takeIf { it.signal == true && !waiting }
        verifiedAt = now
        delayMs = if (waiting) IDLE else ACTIVE
    }

    fun candidate(now: Long): Reading? =
        playing?.takeIf { now - verifiedAt in 0 until VERIFY }

    // 跳过已错过的周期，避免慢查询触发密集重试。
    fun after(duration: Long): Long =
        if (duration >= delayMs) delayMs else maxOf(100L, delayMs - duration)

    companion object {
        const val ACTIVE = 1000L
        const val IDLE = 5000L
        const val VERIFY = 60000L
    }
}
