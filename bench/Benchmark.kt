package local.mi.autoinput

import android.content.Intent
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log

// 仅编入性能测试包，不切换接口或更改设置。
class Benchmark : Monitor() {
    private val handler = Handler(Looper.getMainLooper())
    private var count = 0
    private var bytes = 0L
    private var duration = 0L
    private val stats = object : Runnable {
        override fun run() {
            synchronized(this@Benchmark) {
                Log.i("InputBench", "${SystemClock.elapsedRealtime()} $count $bytes $duration")
            }
            handler.postDelayed(this, 10000)
        }
    }

    @Synchronized override fun onRead(size: Int, millis: Long) {
        count++
        bytes += size
        duration += millis
    }

    override fun onCreate() {
        super.onCreate()
        handler.post(stats)
        handler.postDelayed({ stopSelf() }, 340000)
    }

    override fun onDestroy() {
        handler.removeCallbacksAndMessages(null)
        super.onDestroy()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int) = START_NOT_STICKY
    override fun monitoringAllowed() = true
    override fun switchesAllowed() = false
}
