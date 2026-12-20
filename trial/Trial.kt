package local.mi.autoinput

// 仅用于独立测试包。在 DP 等待，尝试一次 HDMI 1 后停止。
class Trial : Monitor() {
    override val trial = true
    override fun onStartCommand(intent: android.content.Intent?, flags: Int, startId: Int) = START_NOT_STICKY
}
