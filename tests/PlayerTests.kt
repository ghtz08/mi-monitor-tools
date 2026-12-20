package local.mi.autoinput

fun checkPlayer() {
    val transition = Player('V', 'G')
    val absent = Player('V', 'V')
    val playing = Player('G', 'G')
    check(transition.sampledSignal(absent) == null)
    check(absent.sampledSignal(absent) == false)
    check(playing.sampledSignal(playing) == true)
    check(runCatching { absent.sampledSignal(playing) }.isFailure)
    check(runCatching { transition.sampledSignal(null) }.isFailure)
    check(runCatching { playing.sampledSignal(absent) }.isFailure)
    val ui = """
        ACTIVITY com.xiaomi.mitv.tvplayer/.ExternalSourceActivity 219e715 pid=1375 userId=0
          com.xiaomi.mitv.tvplayer.widget.views.TVSurfaceViewParent{6d7a6ed V.E..... ... 0,0-1920,1080 #7f0a0291 app:id/video_surface_parent}
            android.media.tv.TvView{29c688 V.E..... ... 0,0-1920,1080}
              android.media.tv.TvView$3{1772821 V.E..... ... 0,0-1920,1080}
            android.view.View{87c5446 G.ED.... ... 0,0-1920,1080}
          com.xiaomi.mitv.tvplayer.widget.views.SearchingView{2c16607 G.E..... ... 0,0-1920,1080 #7f0a0234 app:id/source_tv_searching}
    """.trimIndent()
    check(Player.parse(ui)?.showingVideo == true)
    check(Player.parse(ui.replace(" G.", " V."))?.showingVideo == false)
    check(Player.parse(ui.replaceFirst(" G.", " V."))?.showingVideo == null)
    check(Player.parse(ui.replace(" G.", " I."))?.showingVideo == null)
    check(Player.parse(ui.replace("video_surface_parent", "missing")) == null)
    check(Player.parse("Permission Denial") == null)
    check(Player.parse(ui + "\n" + ui) == null)
    check(Player.parse(ui.replace("android.view.View", "different")) == null)
}
