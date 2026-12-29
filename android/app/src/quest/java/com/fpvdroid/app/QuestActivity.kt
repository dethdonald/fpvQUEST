package com.fpvdroid.app

import android.app.Presentation
import android.content.Context
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Surface
import android.widget.FrameLayout

/**
 * fpvDROID on the Quest (after kepyur's QuestActivity): [MainActivity]'s radio, settings and words in an immersive scene
 * ([QuestXr]). The picture is a layer of its own that the native screen draws on. Over it, on a second layer, is the
 * closed menu (its status line and info section), drawn by a Presentation on a virtual display whose surface is that
 * layer's; nothing in the scene takes touches. The open menu is a window beside it ([QuestMenuActivity]).
 */
class QuestActivity : MainActivity() {
    companion object {
        /** The running scene, for the menu window (main thread). */
        internal var live: QuestActivity? = null
        private const val OVERLAY_W = 1920
        private const val OVERLAY_H = 1080
        private const val OVERLAY_DPI = 320
    }

    override val headset get() = true
    private val main = Handler(Looper.getMainLooper())
    private lateinit var flightMenu: MenuView   // the closed menu over the picture
    private var display: VirtualDisplay? = null
    private var presentation: Presentation? = null
    private var updater: Updater? = null
    private var fps = 0
    private lateinit var cues: HandCues       // over the picture: what the hands are at
    private lateinit var quick: QuickPanel   // ... and the settings at hand
    private var recording: RecordState = RecordState.Off
    private var inFront = false              // no window is opened while the scene is not in front
    private var placedFor: ViewOpts? = null  // the picture's shape the scene was last told
    private var greeted = false              // the menu has been opened by itself, once

    override fun menus() = if (menu === flightMenu) listOf(flightMenu) else listOf(menu, flightMenu)

    // the overlay display's density: its views are made with this activity's
    override fun attachBaseContext(base: Context) {
        val c = Configuration(base.resources.configuration).apply {
            densityDpi = OVERLAY_DPI
            screenWidthDp = OVERLAY_W * 160 / OVERLAY_DPI
            screenHeightDp = OVERLAY_H * 160 / OVERLAY_DPI
        }
        super.attachBaseContext(base.createConfigurationContext(c))
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        live = this
        super.onCreate(savedInstanceState)
        placeScreen()
        updater = Updater(this, engine::log) { refresh() }
        QuestXr.start(this)
    }

    override fun onStart() {
        super.onStart()
        inFront = true
    }

    override fun onStop() {
        inFront = false
        QuestMenuActivity.close()   // no window left behind without the scene
        super.onStop()
    }

    override fun onDestroy() {
        updater?.close()
        engine.setSurface(null)     // before the layers go
        presentation?.dismiss()
        presentation = null
        display?.release()
        display = null
        QuestXr.stop()
        if (live === this) live = null
        super.onDestroy()
    }

    override fun showOverlay(over: MenuView) {
        flightMenu = over              // on show once the scene has given its surface (onXrSurfaces)
    }

    // (while the menu's window is up Horizon draws hands of its own: ours would be a second pair)
    private fun placeScreen() = settings.let { val on = pictureBox(16f, 9f, it.view)
        placedFor = it.view
        QuestXr.setView(it.passthrough, it.pinned, it.hands, it.showHands && menu === flightMenu, it.screenDeg, it.screenM, it.screenYaw, it.screenPitch,
        it.curve, it.stretchW, it.stretchH, Headset.eyes(it),
        (on.right - on.left) / 16f, (on.bottom - on.top) / 9f) }

    override fun onView() {
        super.onView()
        placeScreen()
    }

    override val update get() = updater?.row
    override val canCurve get() = QuestXr.curveAvailable()
    override fun onCenter() = QuestXr.center()
    override fun onHandTips() {
        settings.learnedMenu = 0
        settings.learnedRow = 0
        settings.learnedMove = 0
        settings.learnedSize = 0
        settings.learnedPanel = 0
        settings.learnedButtons = 0
        closeMenu()
    }
    override fun onUpdate() {
        updater?.press(this)
    }

    override fun shown(st: MenuState) {
        updater?.recording = st.record is RecordState.Recording
        if (settings.view != placedFor) placeScreen()   // the picture took another shape by itself
        if (st.record != recording) {
            recording = st.record
            if (::cues.isInitialized) cues.record = recording
        }
        val f = st.videoStd?.fps ?: return   // no picture: the rate it had stays
        if (f != fps) {
            fps = f
            QuestXr.followVideo(f)
        }
    }

    // ---------------------------------------------------------------------------------------- the menu window
    override fun openMenu() {
        if (inFront) QuestMenuActivity.open(this) else engine.log("quest: menu not opened, the scene is not in front")
    }

    override fun closeMenu() = QuestMenuActivity.close()

    /** The window is up with [of], an open menu: it is the app's from here on. */
    internal fun menuUp(of: MenuView) {
        menu = of
        placeScreen()
        fillMenu()
        refresh()
    }

    /** The window went, whoever closed it. */
    internal fun menuDown(of: MenuView) {
        if (menu !== of) return
        menu = flightMenu
        settings.pattern = TestPattern.NONE   // for setting up only
        onView()
        flightMenu.requestLayout()     // the info section goes by the view settings, which may have changed
        menuClosed()
        if (inFront && ::cues.isInitialized) cues.tips(QuestXr.controllersHeld())
    }

    /** The picture never goes into the menu's preview here. */
    override fun onPreview(left: Int, top: Int, right: Int, bottom: Int, radius: Float) {}

    // ---------------------------------------------------------------------------------------- from the scene's thread
    // (native/quest/quest_jni.cpp looks these up by name, returning Unit)
    @Suppress("unused")
    fun onXrSurfaces(picture: Surface, over: Surface) {
        main.post {
            if (isDestroyed) return@post
            val vd = getSystemService(DisplayManager::class.java)
                .createVirtualDisplay("fpvdroid-overlay", OVERLAY_W, OVERLAY_H, OVERLAY_DPI, over, 0)
            display = vd
            cues = HandCues(this, settings).apply { record = recording }
            quick = QuickPanel(this, settings, QuestXr.curveAvailable(), QuestXr.passthroughAvailable(), HandCues.clicks(this),
                onChange = ::onView, onDone = QuestXr::closePanel, onCenter = ::onCenter, onMenu = ::openMenu)
            quick.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ ->
                quick.place()?.let { QuestXr.setPanel(it[0], it[1], it[2], it[3]) }
            }
            val clear = FrameLayout(this).apply {
                setBackgroundColor(Color.TRANSPARENT)
                addView(flightMenu, FrameLayout.LayoutParams(-1, -1))
                addView(quick, FrameLayout.LayoutParams(-1, -1))
                addView(cues, FrameLayout.LayoutParams(-1, -1))
            }
            presentation = Presentation(this, vd.display).apply {
                window?.setBackgroundDrawable(ColorDrawable(Color.TRANSPARENT))
                setContentView(clear)
                show()
            }
            engine.setSurface(picture)
            engine.log("quest: scene up, passthrough ${if (QuestXr.passthroughAvailable()) "available" else "not available"}")
            if (!greeted) openMenu()   // as on the phone, the menu is open when the app starts
            greeted = true
        }
    }

    @Suppress("unused")
    fun onXrMenu() {
        main.post { if (inFront) QuestMenuActivity.toggle(this) }
    }

    /** The hands hold the screen ([mode] 1: moving it, 2: resizing it), or have let it go here (0). */
    @Suppress("unused")
    fun onXrGrab(mode: Int, deg: Float, m: Float, yaw: Float, pitch: Float) {
        main.post {
            if (isDestroyed || !::cues.isInitialized) return@post
            cues.held(mode, deg, m)
            if (mode != 0) return@post
            settings.screenDeg = deg
            settings.screenM = m
            settings.screenYaw = yaw
            settings.screenPitch = pitch
            onView()   // the 3D and the eyes' places go by the size and distance
            menu.syncHeadset()
        }
    }

    /** The left palm's menu, a hand about to take hold of the screen, and what was just chosen (xr_screen.hpp, HandCue). */
    @Suppress("unused")
    fun onXrHands(palm: Int, choice: Int, near: Int, done: Int) {
        main.post {
            if (isDestroyed || !::cues.isInitialized) return@post
            if (done != PalmChoice.NOTHING.ordinal) cues.chosen(PalmChoice.entries[done])
            cues.hands(Palm.entries[palm], PalmChoice.entries[choice], near)
        }
    }

    /** The settings at hand come or go, or a hand is at them (panel_hand.hpp's State), pointing at [u], [v] of the screen. */
    @Suppress("unused")
    fun onXrPanel(state: Int, u: Float, v: Float) {
        main.post {
            if (isDestroyed || !::quick.isInitialized) return@post
            quick.hand(PanelHand.entries[state], u, v)
            cues.panel = if (quick.up) quick.reach else 0
        }
    }

    @Suppress("unused")
    fun onXrRecord() {
        main.post { onRecord() }
    }

    @Suppress("unused")
    fun onXrEnded() {
        main.post { if (!isFinishing) finish() }
    }
}
