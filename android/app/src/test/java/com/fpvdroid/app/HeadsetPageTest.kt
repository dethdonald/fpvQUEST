package com.fpvdroid.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.view.View
import android.view.ViewGroup
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.io.File
import kotlin.math.roundToInt

/** The headset's View tab ([HeadsetPage]): what its controls set, and each of its sections as a PNG (as [MenuScreenshotTest]). */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [35], qualifiers = "w1100dp-h760dp-land-xhdpi")
class HeadsetPageTest {
    /** As the headset's window draws it (QuestMenuActivity). */
    class Window : android.app.Activity() {
        override fun attachBaseContext(base: Context) {
            super.attachBaseContext(base)
            if (base.resources.configuration.screenHeightDp >= 600) drawForAHeadset()   // (else a test of what is over the picture)
        }
    }

    private class Heard : MenuView.Listener {
        var views = 0
        var centered = 0
        override fun onTune() {}
        var scans = 0
        var closes = 0
        var records = 0
        override fun onScan() { scans++ }
        override fun onRecord() { records++ }
        override fun onView() { views++ }
        override fun onPicture() {}
        override fun onSignal() {}
        override fun onPeek(on: Boolean) {}
        override fun onStatusAction() {}
        override fun onClose() { closes++ }
        override fun onCenter() { centered++ }
        var checks = 0
        override fun onCheckAdapter() { checks++ }
        var adapter = AdapterCheck(Tone.LIVE, "Adapter ready", "TP-Link Archer T3U Plus, on a USB 3 link. Scan or pick a channel",
            "TP-Link Archer T3U Plus (2357:0138): compatible", "Check again")
        override val adapterCheck get() = adapter
        override val update get() = AppUpdate("Build 9 is available. You have build 8", "Update")
    }

    private val heard = Heard()
    private val activity = Robolectric.buildActivity(Window::class.java).setup().get()
    private val s = Settings(activity.getSharedPreferences("headset", Context.MODE_PRIVATE), headset = true)
    private val menu = MenuView(activity, s, heard).also {
        activity.setContentView(it)
        it.showTab(Tab.VIEW, animate = false)
        it.render(MenuState())
    }
    private val page = menu.headsetPage!!

    private fun all(v: View = page.page): List<View> = listOf(v) + ((v as? ViewGroup)?.let { g -> (0 until g.childCount).flatMap { all(g.getChildAt(it)) } } ?: emptyList())
    private fun shown(v: View): List<View> = if (v.visibility != View.VISIBLE) emptyList() else
        listOf(v) + ((v as? ViewGroup)?.let { g -> (0 until g.childCount).flatMap { shown(g.getChildAt(it)) } } ?: emptyList())
    private fun named(words: String) = all().first { it.contentDescription == words }
    private fun text(id: Int) = activity.getString(id)
    private fun row(title: Int) = all().filterIsInstance<SettingRow>().first { r -> all(r).any { it is android.widget.TextView && it.text == text(title) } }

    private fun shoot(name: String, v: View, w: Int, h: Int, under: (Canvas) -> Unit = {}) {
        v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(h, if (h > 0) View.MeasureSpec.EXACTLY else View.MeasureSpec.UNSPECIFIED))
        v.layout(0, 0, v.measuredWidth, v.measuredHeight)
        val b = Bitmap.createBitmap(v.measuredWidth, v.measuredHeight, Bitmap.Config.ARGB_8888)
        b.eraseColor(0xff101216.toInt())
        Canvas(b).let {
            under(it)
            v.draw(it)
        }
        val dir = File(System.getProperty("fpvdroid.shots") ?: "build/menu-shots").also { it.mkdirs() }
        File(dir, "$name.png").outputStream().use { b.compress(Bitmap.CompressFormat.PNG, 100, it) }
        // a control must not be squeezed out of its row
        val squeezed = shown(v).filter { (it is Stepper || it is Segmented || it is PillButton) &&
            (it.width <= 0 || it.right > (it.parent as View).width) }
        if (squeezed.isNotEmpty()) println("squeezed in $name: " + squeezed.map { "${it.javaClass.simpleName} '${it.contentDescription}' ${it.left}..${it.right} of ${(it.parent as View).width}" })
        assertEquals(emptyList<View>(), squeezed)
    }

    @Test fun sections() {
        val d = activity.resources.displayMetrics.density
        shoot("headset-menu", menu, 2200, 1520)
        for ((i, n) in listOf("screen", "eyes", "comfort", "control", "adapter", "app").withIndex()) {
            page.show(i)
            shoot("headset-$n", page.page, (590 * d).roundToInt(), 0)
        }
    }

    private fun live() {
        s.band = 'R'
        s.channelMhz = 5769
        val info = WatchInfo("R4", 5769, offsetMhz = 0.3, format = "NTSC", snrA = 27.0, reception = Reception.Lock(98), usb = 100,
            rateMsps = 40, gainDb = 30, load = 46, phone = PhoneReading(54, 36.4))
        menu.render(MenuState(tone = Tone.LIVE, headline = "R4 \u00b7 5769 MHz", detail = "NTSC \u00b7 60 fps \u00b7 27 dB", radioReady = true,
            locked = true, found = listOf(Found(5769.2, "R4", 31f, "NTSC"), Found(5843.0, "R6", 22f, "NTSC")), info = info,
            record = RecordState.Ready(VideoStd.NTSC)))
    }

    /** The other tabs in the headset's window; and below, what is over the picture in flight, with a sky and field for one. */
    @Test fun tabs() {
        val d = activity.resources.displayMetrics.density
        live()
        for (t in Tab.entries) {
            menu.showTab(t, animate = false)
            shoot("headset-tab-${t.name.lowercase()}", menu, 2200, 1520)
        }
    }

    /** ... at the overlay's own size and density (QuestActivity). */
    @Test @Config(sdk = [35], qualifiers = "w960dp-h540dp-land-320dpi")
    fun flying() {
        live()
        menu.close()
        val w = 1920
        val h = 1080
        menu.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY))
        menu.layout(0, 0, w, h)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
        shoot("headset-flying", menu, w, h) { c ->
            val at = pictureBox(w.toFloat(), h.toFloat(), s.view)
            c.drawColor(android.graphics.Color.BLACK)
            c.drawRect(at.left, at.top, at.right, at.bottom, android.graphics.Paint().apply {
                shader = android.graphics.LinearGradient(0f, at.top, 0f, at.bottom, intArrayOf(0xff4a8cc8.toInt(), 0xffa9c6d8.toInt(),
                    0xff5d7a3c.toInt(), 0xff36501f.toInt()), floatArrayOf(0f, 0.5f, 0.52f, 1f), android.graphics.Shader.TileMode.CLAMP)
            })
        }
    }

    /** What the hands are shown, over a plain picture; and that the tips go once the gestures are known. */
    @Test @Config(sdk = [35], qualifiers = "w960dp-h540dp-land-320dpi")
    fun cues() {
        var clicks = 0
        val c = HandCues(activity, s) { clicks++ }
        val field = { on: Canvas -> on.drawColor(0xff5f86a0.toInt()) }
        fun words() = all(c).filterIsInstance<android.widget.TextView>().last().let { if (it.visibility == View.VISIBLE) it.text.toString() else null }
        fun picture(name: String) = shoot("headset-hand-$name", c, 1920, 1080, field)
        c.record = RecordState.Ready(VideoStd.NTSC)
        c.tips(controllers = false)
        assertEquals(text(R.string.hand_tips), words())
        picture("tips")
        c.hands(Palm.READY, PalmChoice.MENU, 0)
        assertEquals(text(R.string.hand_palm_more), words())
        picture("palm")
        c.hands(Palm.PRESSED, PalmChoice.MENU, 0)
        c.hands(Palm.OPEN, PalmChoice.MENU, 0)
        c.hands(Palm.OPEN, PalmChoice.RECORD, 0)
        assertEquals(2, clicks)   // the pinch, and the slide
        picture("row")
        c.chosen(PalmChoice.RECORD)
        c.hands(Palm.AWAY, PalmChoice.MENU, 0)
        assertEquals(text(R.string.hand_recording), words())
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(2))
        assertEquals(null, words())
        c.hands(Palm.AWAY, PalmChoice.MENU, 1)
        assertEquals(text(R.string.hand_raised), words())
        c.hands(Palm.AWAY, PalmChoice.MENU, 2)
        c.held(1, 62f, 1.4f)
        c.hands(Palm.AWAY, PalmChoice.MENU, 0)
        picture("held")
        repeat(HandCues.LEARNED) {
            c.held(0, 62f, 1.4f)
            c.held(1, 62f, 1.4f)
            c.held(2, 62f, 1.4f)
            c.chosen(PalmChoice.MENU)
        }
        c.held(0, 62f, 1.4f)
        c.hands(Palm.AWAY, PalmChoice.MENU, 1)
        assertEquals(null, words())   // known: a raised hand is left alone
        c.tips(controllers = false)
        assertEquals(null, words())
        c.tips(controllers = true)
        assertEquals(text(R.string.hand_tips_buttons), words())
    }

    /** The settings at hand: a pinch slides one from where it is, a switch turns as it is let go, and all of it is seen. */
    @Test @Config(sdk = [35], qualifiers = "w960dp-h540dp-land-320dpi")
    fun quickPanel() {
        var changes = 0
        var done = 0
        val q = QuickPanel(activity, s, canCurve = true, canPassthrough = true, click = {}, onChange = { changes++ }, onDone = { done++ })
        val c = HandCues(activity, s) {}
        val both = android.widget.FrameLayout(activity).apply { addView(q); addView(c) }
        val field = { on: Canvas -> on.drawColor(0xff5f86a0.toInt()) }
        fun lay() {
            both.measure(View.MeasureSpec.makeMeasureSpec(1920, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(1080, View.MeasureSpec.EXACTLY))
            both.layout(0, 0, 1920, 1080)
        }
        lay()
        val at = q.place()!!
        assertEquals(true, at[0] > 0 && at[1] > 0.6f && at[2] < 1 && at[3] < 1)
        fun middle(title: Int): Pair<Float, Float> {
            val t = all(q).first { it.contentDescription == text(title) }
            var x = t.width / 2f
            var y = t.height / 2f
            var v: View = t
            while (v !== q) { x += v.left; y += v.top; v = v.parent as View }
            return x / 1920 to y / 1080
        }
        assertEquals(false, q.up)
        q.hand(PanelHand.UP, 0f, 0f)
        c.panel = q.reach
        assertEquals(true, q.up)
        // a pinch alone changes nothing; slid, the slider goes with it, and no further than its end
        val (x, y) = middle(R.string.quick_curve)
        q.hand(PanelHand.OVER, x, y)
        q.hand(PanelHand.PRESSED, x, y)
        q.hand(PanelHand.PRESSED, x + 0.004f, y)
        assertEquals(0f, s.curve, 0f)
        assertEquals(0, changes)
        q.hand(PanelHand.PRESSED, x + QuickPanel.SLACK + QuickPanel.TRAVEL / 2, y - 0.3f)
        assertEquals(0.5f, s.curve, 1e-4f)
        lay()
        q.hand(PanelHand.PRESSED, x + QuickPanel.SLACK + QuickPanel.TRAVEL / 2, y)
        shoot("headset-hand-panel", both, 1920, 1080, field)
        q.hand(PanelHand.PRESSED, 1f, y)
        assertEquals(1f, s.curve, 0f)
        q.hand(PanelHand.OVER, x, y)
        assertEquals(1f, s.curve, 0f)
        assertEquals(1, s.learnedPanel)
        // the blur
        val (bx, by) = middle(R.string.hs_blur)
        q.hand(PanelHand.PRESSED, bx, by)
        q.hand(PanelHand.PRESSED, bx + QuickPanel.SLACK + QuickPanel.TRAVEL / 3, by)
        q.hand(PanelHand.OVER, bx, by)
        assertEquals(0.1f, s.view.headset!!.look.blur, 1e-4f)
        // the switch
        val (px, py) = middle(R.string.vr_passthrough)
        q.hand(PanelHand.PRESSED, px, py)
        assertEquals(false, s.passthrough)
        q.hand(PanelHand.OVER, px, py)
        assertEquals(true, s.passthrough)
        q.hand(PanelHand.PRESSED, px, py)
        q.hand(PanelHand.OVER, x, y)      // slid off it: as it was
        assertEquals(true, s.passthrough)
        val (dx, dy) = middle(R.string.quick_done)
        q.hand(PanelHand.PRESSED, dx, dy)
        q.hand(PanelHand.OVER, dx, dy)
        assertEquals(1, done)
        q.hand(PanelHand.OFF, 0f, 0f)
        assertEquals(false, q.up)
        // a headset without passthrough: neither it nor a setting beside it is pressed there
        s.passthrough = false
        val without = QuickPanel(activity, s, canCurve = true, canPassthrough = false, click = {}, onChange = {}, onDone = {})
        shoot("headset-hand-panel-less", without.apply { hand(PanelHand.UP, 0f, 0f) }, 1920, 1080, field)
        without.hand(PanelHand.PRESSED, px, py)
        without.hand(PanelHand.OVER, px, py)
        assertEquals(false, s.passthrough)
    }

    @Test fun steps() {
        named("Screen size +").performClick()
        assertEquals(56f, s.screenDeg, 1e-4f)
        repeat(2) { named("Screen size \u2212").performClick() }
        assertEquals(54f, s.screenDeg, 1e-4f)
        assertEquals(3, heard.views)
        repeat(200) { named("Screen size +").performClick() }
        assertEquals(Headset.SIZE_MAX, s.screenDeg, 0f)
        named(text(R.string.horizontal_offset) + " +").performClick()   // to the right: the settings have + to the left
        assertEquals(-0.5, Math.toDegrees(s.screenYaw.toDouble()), 1e-3)
    }

    /** The menu worked by a pinch (SteadyFrame): one that trembles, misses by a little, or slips as the fingers close. */
    @Test fun pinches() {
        (menu.parent as ViewGroup).removeView(menu)
        val f = SteadyFrame(activity).apply { addView(menu, android.widget.FrameLayout.LayoutParams(-1, -1)) }
        activity.setContentView(f)
        val dp = activity.resources.displayMetrics.density
        page.show(3)
        fun lay() {
            f.measure(View.MeasureSpec.makeMeasureSpec(2200, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(1520, View.MeasureSpec.EXACTLY))
            f.layout(0, 0, f.measuredWidth, f.measuredHeight)
        }
        lay()
        var now = 10_000L
        var began = 0L
        fun send(action: Int, x: Float, y: Float, hover: Boolean = false) {
            val e = android.view.MotionEvent.obtain(began, now, action, x, y, 0)
            if (hover) f.dispatchHoverEvent(e) else f.dispatchTouchEvent(e)
            e.recycle()
            now += 16
        }
        fun press(x: Float, y: Float, vararg by: Pair<Float, Float>) {
            began = now
            send(android.view.MotionEvent.ACTION_DOWN, x, y)
            for ((dx, dy) in by) send(android.view.MotionEvent.ACTION_MOVE, x + dx * dp, y + dy * dp)
            val (dx, dy) = by.lastOrNull() ?: (0f to 0f)
            send(android.view.MotionEvent.ACTION_UP, x + dx * dp, y + dy * dp)
            org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
        }
        fun box(v: View) = android.graphics.Rect(0, 0, v.width, v.height).also { f.offsetDescendantRectToMyCoords(v, it) }
        val scroller = generateSequence(page.page as View) { it.parent as? View }.first { it is android.widget.ScrollView }
        // a trembling pinch on a switch's row: it turns, and the page stays
        val hands = box(row(R.string.vr_hands))
        press(hands.left + 40 * dp, hands.exactCenterY(), 5f to 14f, -3f to 20f, 4f to -12f)
        assertEquals(false, s.hands)
        assertEquals(0, scroller.scrollY)
        // the outline is what will be pressed
        send(android.view.MotionEvent.ACTION_HOVER_MOVE, hands.exactCenterX(), hands.exactCenterY(), hover = true)
        shoot("headset-menu-pointed", f, 2200, 1520)
        // beside a button: the button
        val center = box(all(row(R.string.vr_center)).filterIsInstance<PillButton>().single())
        val was = heard.centered
        press(center.right + 12 * dp, center.bottom + 4 * dp)
        assertEquals(was + 1, heard.centered)
        // pointed at one choice, and slipped onto the next as the fingers closed
        val moves = box(all(row(R.string.hs_moves)).filterIsInstance<Segmented>().single())
        repeat(12) { send(android.view.MotionEvent.ACTION_HOVER_MOVE, moves.exactCenterX() + 20 * dp, moves.exactCenterY(), hover = true) }
        repeat(3) { send(android.view.MotionEvent.ACTION_HOVER_MOVE, moves.exactCenterX() - 8 * dp, moves.exactCenterY(), hover = true) }
        press(moves.exactCenterX() - 10 * dp, moves.exactCenterY())
        assertEquals(true, s.pinned)
        // ... and pressed there with no slip, that one
        now += 1000
        press(moves.exactCenterX() - 10 * dp, moves.exactCenterY())
        assertEquals(false, s.pinned)
        // far from any: nothing
        val before = heard.views
        press(3 * dp, 3 * dp)
        assertEquals(before, heard.views)
        // a pull is still a scroll, wherever it begins, and turns nothing
        val pass = s.passthrough
        page.show(0)
        lay()
        val y = box(row(R.string.vr_screen_size)).exactCenterY()
        press(hands.left + 40 * dp, y, *Array(12) { 0f to -10f * (it + 1) })
        assertEquals(true, scroller.scrollY > 40 * dp)
        assertEquals(pass, s.passthrough)
        // a slider still goes with the hand
        scroller.scrollTo(0, 0)
        val slide = all(row(R.string.vr_screen_size)).filterIsInstance<Slider>().single()
        val at = box(slide)
        press(at.left + slide.xOf(s.screenDeg), at.exactCenterY() + 3 * dp, *Array(10) { 6f * (it + 1) to 0f })
        assertEquals(true, s.screenDeg > Headset.SIZE + 10)
    }

    /** The bar along the bottom, on every tab; and the buttons that turn a page. */
    @Test fun bar() {
        live()
        shoot("headset-menu-channel", menu.also { it.showTab(Tab.CHANNEL, animate = false) }, 2200, 1520)
        menu.showTab(Tab.VIEW, animate = false)
        fun idle() = org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
        val bar = all(menu).filterIsInstance<HeadsetBar>().single()
        fun press(words: Int) = all(bar).filterIsInstance<PillButton>().first { it.text.toString() == text(words) }.also {
            // (Meta's 60 dp for what matters, in the window's own dp)
            assertEquals(true, it.height >= 60 * 2 && it.width >= 60 * 2)
            it.performClick()
        }
        press(R.string.record)
        press(R.string.vr_center_button)
        press(R.string.bar_room_on)
        assertEquals(true, s.passthrough)
        press(R.string.bar_room_off)
        assertEquals(false, s.passthrough)
        press(R.string.bar_watch)
        assertEquals(listOf(1, 1, 1), listOf(heard.records, heard.centered, heard.closes))
        press(R.string.scan)
        assertEquals(1, heard.scans)
        menu.showTab(Tab.VIEW, animate = false)
        page.show(0)
        menu.measure(View.MeasureSpec.makeMeasureSpec(2200, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(1520, View.MeasureSpec.EXACTLY))
        menu.layout(0, 0, 2200, 1520)
        idle()
        val scroller = generateSequence(page.page as View) { it.parent as? View }.first { it is android.widget.ScrollView }
        val up = all(menu).first { it.contentDescription == text(R.string.a11y_page_up) }
        val down = all(menu).first { it.contentDescription == text(R.string.a11y_page_down) }
        assertEquals(listOf(false, true), listOf(up.isEnabled, down.isEnabled))
        scroller.scrollTo(0, 100_000)
        assertEquals(listOf(true, false), listOf(up.isEnabled, down.isEnabled))
        menu.close()
        assertEquals(View.GONE, bar.visibility)   // nothing of it over the picture
    }

    @Test fun adapterFollowsWhatIsPluggedIn() {
        page.show(4)
        fun says(words: String) = all().any { it is android.widget.TextView && it.text.toString() == words }
        assertEquals(true, says("Adapter ready"))
        heard.adapter = AdapterCheck(Tone.WARN, "Not a compatible adapter", "Another chip", "USB disk (1234:5678): not compatible", "Check again")
        menu.render(MenuState())
        assertEquals(true, says("Not a compatible adapter"))
        assertEquals(true, says("USB disk (1234:5678): not compatible"))
        val b = all().filterIsInstance<PillButton>().single()
        b.performClick()
        assertEquals(1, heard.checks)
        assertEquals(text(R.string.adapter_checking), b.text.toString())
        assertEquals(false, b.isEnabled)
        org.robolectric.Shadows.shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(1))
        assertEquals("Check again", b.text.toString())
        assertEquals(true, b.isEnabled)
    }

    @Test fun presetsKeepWhatWasSetByHand() {
        assertEquals(ScreenPreset.TRADITIONAL, ScreenPreset.of(s))   // a new install's
        named("Distance +").performClick()
        assertEquals(ScreenPreset.CUSTOM, ScreenPreset.of(s))
        val mine = ScreenSetup.of(s)
        ScreenPreset.choose(ScreenPreset.IMMERSIVE, s)
        assertEquals(ScreenPreset.IMMERSIVE, ScreenPreset.of(s))
        ScreenPreset.choose(ScreenPreset.COMPACT, s)
        ScreenPreset.choose(ScreenPreset.CUSTOM, s)
        assertEquals(mine, ScreenSetup.of(s))
        // ... across a restart
        assertEquals(mine, ScreenSetup.of(Settings(activity.getSharedPreferences("headset", Context.MODE_PRIVATE), headset = true)))
    }

    @Test fun eyesAndLook() {
        page.show(1)
        named(text(R.string.hs_left_y) + " +").performClick()
        assertEquals(0.1f, s.leftY, 1e-4f)
        all(row(R.string.hs_align_reset)).filterIsInstance<PillButton>().single().performClick()
        assertEquals(0f, s.leftY, 0f)
        page.show(2)
        all(row(R.string.hs_easy)).filterIsInstance<PillButton>().single().performClick()
        assertEquals(HeadsetPage.EASY, s.view.headset!!.look)
        all(row(R.string.hs_look_reset)).filterIsInstance<PillButton>().single().performClick()
        assertEquals(Look(), s.view.headset!!.look)
        page.show(3)
        all(row(R.string.vr_center)).filterIsInstance<PillButton>().single().performClick()
        assertEquals(1, heard.centered)
    }
}
