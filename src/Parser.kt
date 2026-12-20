package local.mi.autoinput

object Parser {
    private val sessions = Regex("""(?m)^\s*inputId:\s*(\S+)""")
    fun session(tv: String): Port? {
        val id = sessions.findAll(tv).singleOrNull()?.groupValues?.get(1)
        return Port.entries.find { it.inputId == id }
    }

    fun foreground(dump: String): Boolean? {
        val line = dump.lineSequence().filter { "topResumedActivity=" in it }.singleOrNull()
            ?: return null
        if ("ActivityRecord{" !in line) return null
        return " com.xiaomi.mitv.tvplayer/.ExternalSourceActivity " in line
    }

    private val statesByPort = Port.entries.associateWith { p -> Regex("""/HW${p.hw}: info: .*?; state[:=]\s*(\d+)""") }
    private val cablesByPort = Port.entries.associateWith { p -> Regex("""TvInputHardwareInfo \{id=${p.hw},[^}]*?cable_connection_status=(\d+)""") }
    fun connection(tv: String, p: Port, api: Int?): Boolean? {
        val states = statesByPort.getValue(p)
            .findAll(tv).map { it.groupValues[1].toIntOrNull() }.toList() + api
        val cables = cablesByPort.getValue(p)
            .findAll(tv).map { it.groupValues[1].toIntOrNull() }
        val values = states.mapNotNull { when (it) { 0, 1 -> true; 2 -> false; else -> null } } +
            cables.mapNotNull { when (it) { 1 -> true; 2 -> false; else -> null } }
        return values.distinct().singleOrNull()
    }
}
