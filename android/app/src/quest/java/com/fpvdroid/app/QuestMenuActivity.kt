package com.fpvdroid.app

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.os.SystemClock
import android.view.Gravity
import android.widget.FrameLayout

/**
 * The Quest's menu (after kepyur's QuestMenuActivity): the phone's own menu in a 2D window that Horizon shows over the
 * running scene and works with its own pointer (ray and pinch, scrolling, moving, resizing). [QuestActivity] opens and
 * closes it, and it finishes itself when it is not wanted (closed while it was starting, or brought back by Horizon
 * without the scene). Everything static here is touched on the main thread only.
 */
class QuestMenuActivity : Activity() {
    companion object {
        private var wanted = false
        private var startingUntil = 0L   // uptime ms: a start is on its way
        private var shown: QuestMenuActivity? = null

        /** Shows the window. Never closes it. */
        internal fun open(from: QuestActivity) {
            wanted = true
            if (shown?.isFinishing == false || SystemClock.uptimeMillis() < startingUntil) return
            startingUntil = SystemClock.uptimeMillis() + 2000
            from.startActivity(Intent(from, QuestMenuActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        }

        /** The gesture and the button that open it close it too; not in the moment after, when it is still on its way. */
        internal fun toggle(from: QuestActivity) {
            val up = shown?.takeIf { !it.isFinishing }
            if (up == null) open(from) else if (SystemClock.uptimeMillis() - up.since > 1000) close()
        }

        /** Also while it is still starting: it finishes itself when it arrives. */
        internal fun close() {
            wanted = false
            shown?.let {
                it.finish()
                it.gone()
            }
        }
    }

    private var menu: MenuView? = null
    private val since = SystemClock.uptimeMillis()

    override fun attachBaseContext(base: Context) {
        super.attachBaseContext(base)
        drawLargerOnATablet()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        startingUntil = 0
        val scene = QuestActivity.live
        if (!wanted || scene == null) {
            finish()
            return
        }
        shown = this
        val root = FrameLayout(this).apply { setBackgroundColor(Color.BLACK) }
        // the preview, which on the phone has the picture: here a word on what a press on it does
        val note = label(this, getString(R.string.vr_close_menu), 13.5f, Skin.TEXT_2).apply { gravity = Gravity.CENTER }
        root.addView(note, FrameLayout.LayoutParams(0, 0))
        val m = MenuView(this, scene.settings, object : MenuView.Listener by scene {
            override fun onPreview(left: Int, top: Int, right: Int, bottom: Int, radius: Float) {
                note.post {   // (not amid the layout that says so)
                    note.layoutParams = FrameLayout.LayoutParams(right - left, bottom - top).apply {
                        leftMargin = left
                        topMargin = top
                    }
                }
            }
        })
        root.addView(m, FrameLayout.LayoutParams(-1, -1))
        setContentView(root)
        menu = m
        scene.menuUp(m)
    }

    override fun onDestroy() {
        gone()
        super.onDestroy()
    }

    /** The menu goes back to the scene; once. */
    private fun gone() {
        if (shown === this) {
            shown = null
            wanted = false
        }
        menu?.let { QuestActivity.live?.menuDown(it) }
        menu = null
    }
}
