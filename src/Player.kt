package local.mi.autoinput

// 反映小米播放器的界面状态，无法证明硬件已锁定视频信号。
data class Player(val cover: Char, val searching: Char) {
    val showingVideo: Boolean?
        get() = when {
            cover == 'V' && searching == 'V' -> false
            cover == 'G' && searching == 'G' -> true
            else -> null
        }

    // 无信号提示比黑色遮罩晚几秒出现。
    // 保留过渡期间的计时，切换前须再次确认两者状态稳定。
    fun sampledSignal(end: Player?): Boolean? {
        if (this == Player('V', 'G') && end == Player('V', 'V')) return null
        check(this == end && (showingVideo != null || this == Player('V', 'G'))) {
            "播放器画面正在变化"
        }
        return showingVideo
    }

    companion object {
        private const val ACTIVITY = "com.xiaomi.mitv.tvplayer/.ExternalSourceActivity"
        private const val WIDGETS = "com.xiaomi.mitv.tvplayer.widget.views."
        private val flag = Regex("""\{[a-fA-F0-9]+ ([VIG])""")
        private fun String.visibility() = flag.find(this)?.groupValues?.get(1)?.singleOrNull()

        // 此固件输出的 mCreated=truemResumed=true 中间没有分隔符。
        fun resumed(text: String): Boolean {
            val line = text.lineSequence().singleOrNull { "mResumed=" in it } ?: return false
            return "mResumed=true " in line && "mStopped=false" in line
        }

        fun parse(text: String): Player? {
            val lines = text.lines()
            val activity = lines.singleOrNull { it.trimStart().startsWith("ACTIVITY ") } ?: return null
            if (!activity.trimStart().startsWith("ACTIVITY $ACTIVITY ")) return null
            val surface = lines.indices.singleOrNull {
                lines[it].trimStart().startsWith(WIDGETS + "TVSurfaceViewParent{") &&
                    lines[it].endsWith(" app:id/video_surface_parent}")
            } ?: return null
            val parent = lines[surface]
            if (parent.visibility() != 'V') return null
            val sibling = parent.takeWhile { it == ' ' } + WIDGETS + "SearchingView{"
            val search = lines.indices.singleOrNull {
                lines[it].startsWith(sibling) && lines[it].endsWith(" app:id/source_tv_searching}")
            } ?: return null
            if (search <= surface) return null
            val indent = parent.takeWhile { it == ' ' } + "  "
            val children = lines.subList(surface + 1, search)
            if (!children.all { it.startsWith(indent) }) return null
            val tv = children.singleOrNull { it.startsWith(indent + "android.media.tv.TvView{") } ?: return null
            if (tv.visibility() != 'V') return null
            val cover = children.singleOrNull { it.startsWith(indent + "android.view.View{") } ?: return null
            return Player(cover.visibility() ?: return null, lines[search].visibility() ?: return null)
        }
    }
}
