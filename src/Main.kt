package local.mi.autoinput

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.widget.*

class Main : Activity() {
    private lateinit var column: LinearLayout

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        PlayerEvents.manual = true
        if (!PlayerEvents.bound && prefs.getBoolean("enabled", false)) {
            runCatching { startForegroundService(Intent(this, Monitor::class.java)) }
                .onFailure { record("恢复监测失败 ${it.javaClass.simpleName}") }
        }
        val scroll = ScrollView(this)
        column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(60, 32, 60, 60)
        }
        scroll.addView(column)
        setContentView(scroll)
        note("输入源助手    /    REDMI G Pro 27U", 28f)
        note("仅在外部输入源画面工作。开启后，信号丢失将自动切换接口。")
        toggle("自动切换", "enabled", false) { enabled ->
            val service = Intent(this, Monitor::class.java)
            if (enabled && !PlayerEvents.bound) startForegroundService(service) else stopService(service)
        }
        toggle("开机自启", "boot", true)
        val binding = note("")
        binding.text = if (PlayerEvents.bound) "已连接系统播放器窗口通知" else "未连接播放器窗口通知，使用普通前台服务"
        column.addView(Button(this).apply {
            text = "打开系统无障碍设置（可选）"
            setOnClickListener {
                runCatching { startActivity(Intent(android.provider.Settings.ACTION_ACCESSIBILITY_SETTINGS)) }
                    .onFailure { record("系统未提供无障碍设置入口") }
            }
        })
        timing("日常掉信号", "loss", config().loss, listOf(1, 2, 3, 5, 10, 15, 20, 30))
        timing("进入或切换接口", "wait", config().wait, listOf(5, 10, 15, 20, 30, 45, 60))
        note("参与搜索的接口    /    至少保留一个", 20f)
        val order = config().order.toMutableList()
        val priority = Button(this)
        fun saveOrder() {
            priority.text = "调整顺序    " + order.joinToString(" → ") { it.label }
            prefs.edit().putString("order", order.joinToString(",") { it.name }).apply()
        }
        for (port in Port.entries) {
            column.addView(CheckBox(this).apply {
                text = port.label
                isChecked = port in order
                setOnClickListener {
                    if (isChecked) order.add(port)
                    else if (order.size > 1) order.remove(port)
                    else isChecked = true
                    saveOrder()
                }
            })
        }
        priority.setOnClickListener {
            val permutations = when (order.size) {
                3 -> Port.entries.flatMap { first ->
                    val rest = Port.entries - first
                    listOf(listOf(first) + rest, listOf(first) + rest.reversed())
                }
                else -> listOf(order.toList(), order.reversed())
            }
            val next = permutations[(permutations.indexOf(order) + 1) % permutations.size]
            order.clear()
            order.addAll(next)
            saveOrder()
        }
        saveOrder()
        column.addView(priority)
        note("最近运行记录    /    最新在上", 20f)
        val history = note("")
        fun refresh() { history.text = prefs.getString("events", "").orEmpty().ifEmpty { "暂无记录" } }
        column.addView(Button(this).apply {
            text = "刷新记录"
            setOnClickListener { refresh() }
        }, column.childCount - 1)
        refresh()
    }

    private fun note(value: String, size: Float = 16f) = TextView(this).apply {
        text = value
        textSize = size
        setTextColor(Color.WHITE)
        setPadding(8, 14, 8, 12)
        column.addView(this)
    }

    private fun toggle(title: String, key: String, default: Boolean, change: (Boolean) -> Unit = {}) {
        column.addView(CheckBox(this).apply {
            text = title
            isChecked = prefs.getBoolean(key, default)
            setOnClickListener {
                prefs.edit().putBoolean(key, isChecked).apply()
                change(isChecked)
            }
        })
    }

    private fun timing(title: String, key: String, value: Int, choices: List<Int>) {
        var index = choices.indexOf(value)
        column.addView(Button(this).apply {
            text = "$title    $value 秒"
            setOnClickListener {
                index = (index + 1) % choices.size
                prefs.edit().putInt(key, choices[index]).apply()
                text = "$title    ${choices[index]} 秒"
            }
        })
    }
}
