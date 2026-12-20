package local.mi.autoinput

import local.mi.autoinput.Port.*

fun main() {
    checkPlayer()
    checkCadence()
    val all = Port.entries.toSet()
    val a = Reading(HDMI1, false, all)
    val b = a.copy(current = HDMI2)
    val d = a.copy(current = DP)
    val good = a.copy(signal = true)
    var count = 0
    fun scenario(body: Search.() -> Unit) { Search().body(); count++ }
    fun Search.hold(r: Reading, times: IntRange) {
        for (s in times) check(tick(s * 1000L, r) == null) { "unexpected at $s" }
    }
    scenario {
        hold(good, 0..1)
        hold(a, 2..4)
        check(tick(5000, a) == HDMI2)
        hold(a, 6..6)
        hold(b, 7..26)
        check(tick(27000, b) == DP)
        hold(d, 28..47)
        check(tick(48000, d) == HDMI1)
        hold(a, 49..150)
        hold(good, 151..152)
        hold(a, 153..155)
        check(tick(156000, a) == HDMI2)
    }
    scenario {
        hold(a, 0..19)
        check(tick(20000, a) == HDMI2)
        hold(b, 21..39)
        hold(b.copy(signal = true), 40..80)
    }
    scenario {
        hold(good, 0..0)
        hold(a, 1..3)
        hold(good, 4..7)
        hold(a, 8..9)
        check(tick(10000, null) == null)
        hold(a, 11..13)
        check(tick(14000, a) == HDMI2)
        hold(d, 15..34)
        check(tick(35000, d) == HDMI1)
    }
    scenario {
        hold(a, 0..19)
        stop("离开")
        hold(a, 20..39)
        check(tick(40000, a) == HDMI2)
        hold(a, 41..100)
    }
    scenario {
        hold(a.copy(connected = setOf(HDMI1)), 0..70)
        val r = a.copy(connected = setOf(DP))
        hold(r, 71..90)
        check(tick(91000, r) == DP)
        hold(d.copy(connected = setOf(DP)), 92..111)
        check(tick(112000, d.copy(connected = setOf(DP))) == HDMI1)
    }
    scenario {
        hold(good, 0..1)
        hold(a, 2..4)
        hold(a, 9..11)
        check(tick(12000, a) == HDMI2)
    }
    scenario {
        hold(a, 0..19)
        check(tick(20000, a) == HDMI2)
        hold(b.copy(signal = null), 21..29)
        hold(b, 30..40)
        check(tick(41000, b) == DP)
    }
    scenario {
        hold(good, 0..2)
        hold(a.copy(signal = null), 3..14)
        hold(good, 15..16)
        hold(a.copy(signal = null), 17..19)
        check(tick(20000, a) == HDMI2)
    }
    // 模拟两条 HDMI 线均已接入、DP 未连接的场景。
    scenario {
        val hdmi = setOf(HDMI1, HDMI2)
        val console = b.copy(connected = hdmi)
        val pc = a.copy(connected = hdmi)
        hold(console.copy(signal = true), 0..3)
        hold(console.copy(signal = null), 4..5)
        hold(console, 6..6)
        check(tick(7000, console) == HDMI1)
        hold(pc, 8..27)
        check(tick(28000, pc) == HDMI2)
        hold(console, 29..180)
        check(waitingForChange)
        hold(console.copy(signal = true), 181..182)
        check(!waitingForChange)
    }
    Search(Config(listOf(DP, HDMI2, HDMI1))).apply {
        hold(a, 0..19)
        check(tick(20000, a) == DP)
    }
    val tv = "inputId: ${HDMI1.inputId}\n${HDMI1.inputId}: info: test; state=0"
    check(Parser.session(tv) == HDMI1)
    check(Parser.session(tv + "\n" + tv) == null)
    check(Parser.connection(tv, HDMI1, 0) == true)
    check(Parser.connection(tv, HDMI1, 2) == null)
    check(Parser.foreground("Permission Denial") == null)
    check(Parser.foreground("topResumedActivity=ActivityRecord{0 u0 com.xiaomi.mitv.tvplayer/.ExternalSourceActivity t0}") == true)
    var replayed = 0
    generateSequence(::readLine).forEach { line ->
        val (front, dump) = line.split(" ").map { String(java.util.Base64.getDecoder().decode(it)) }
        check(Parser.foreground(front) == true)
        check(Parser.session(dump) == HDMI1)
        check(Parser.connection(dump, HDMI1, null) == true)
        check(Parser.connection(dump, HDMI2, null) == true)
        check(Parser.connection(dump, DP, null) == false)
        replayed++
    }
    check(replayed > 0) { "缺少公开回放样本" }
    println("已回放 1 份公开样本和 ${replayed - 1} 份本地快照")
    println("通过 ${count} 个搜索场景及优先级、解析检查")
}
