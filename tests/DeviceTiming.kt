package local.mi.autoinput

import android.os.SystemClock

// 仅供实机测试，向状态机注入模拟时间线，不操作显示器。
object DeviceTiming {
    @JvmStatic fun main(args: Array<String>) {
        val search = Search()
        val ports = setOf(Port.HDMI1, Port.HDMI2)
        val playing = Reading(Port.HDMI1, true, ports)
        val lost = playing.copy(signal = false)
        fun now() = SystemClock.elapsedRealtime()
        check(search.tick(now(), playing) == null)
        var start = now()
        check(search.tick(start, lost) == null)
        Thread.sleep(1500)
        check(search.tick(now(), lost) == null)
        Thread.sleep(1250)
        check(search.tick(now(), playing) == null)
        println("短暂丢信号后恢复，耗时 ${now()-start} 毫秒，未切换")
        start = now()
        check(search.tick(start, lost.copy(signal = null)) == null)
        while (true) {
            Thread.sleep(100)
            val t = now()
            val elapsed = t - start
            check(elapsed < 4000)
            val request = search.tick(t, if (elapsed < 2000) lost.copy(signal = null) else lost)
            if (elapsed < 3000) check(request == null)
            else {
                check(request == Port.HDMI2)
                println("模拟丢信号，请求切换到 $request，耗时 ${elapsed} 毫秒，未实际切换")
                return
            }
        }
    }
}
