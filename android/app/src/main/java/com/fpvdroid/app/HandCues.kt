package com.fpvdroid.app

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.media.AudioManager
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import kotlin.math.roundToInt

/** The left palm's menu, in native/quest/palm_menu.hpp's order. */
enum class Palm { AWAY, READY, PRESSED, OPEN }

/** ... and what it has, left to right; and nothing (the hand lowered). */
enum class PalmChoice { CENTER, MENU, RECORD, NOTHING }

/**
 * What the headset shows over the picture of what the hands are at: hands cannot feel a press, so each step of a gesture
 * is seen, and heard, as it is taken. A frame round the picture while it is held, the palm's row of three, and a line of
 * words. The words that teach a gesture go once it has been made a few times ([LEARNED]).
 */
@SuppressLint("ViewConstructor")
class HandCues(ctx: Context, private val s: Settings, private val click: () -> Unit = clicks(ctx)) : FrameLayout(ctx) {
    private val frame = View(ctx).apply { visibility = GONE }
    private val words = label(ctx, "", 20f, Skin.TEXT, medium = true).apply {
        background = pill()
        gravity = Gravity.CENTER
        setLineSpacing(dp(8f), 1f)
        setPadding(dpi(22f), dpi(12f), dpi(22f), dpi(12f))
        visibility = GONE
    }
    private val cells = listOf(R.string.vr_center_button, R.string.hand_menu, R.string.record).map {
        label(ctx, str(it), 20f, Skin.TEXT, medium = true).apply { gravity = Gravity.CENTER }
    }
    private val row = LinearLayout(ctx).apply {
        background = pill()
        setPadding(dpi(6f), dpi(6f), dpi(6f), dpi(6f))
        cells.forEach { addView(it, LinearLayout.LayoutParams(dpi(150f), dpi(72f))) }
        visibility = GONE
    }

    /** Whether a clip can be made now, and is being made: the row's Record. */
    var record: RecordState = RecordState.Off
        set(v) {
            field = v
            cells[2].text = str(if (v is RecordState.Recording) R.string.vr_record_stop else R.string.record)
            cells[2].alpha = if (v is RecordState.Off || v is RecordState.Saving) 0.4f else 1f
        }

    private var palm = Palm.AWAY
    private var choice = PalmChoice.MENU
    private var near = 0          // ScreenGrab's cue: 1 a hand is raised, 2 it is pinched and not held long enough yet
    private var grab = 0          // 1 the screen is moved, 2 resized
    private var size = ""
    /** How much of the bottom the settings at hand take (pixels; 0: they are not up): the words go above them. */
    var panel = 0
        set(v) {
            if (field == v) return
            field = v
            words.layoutParams = (words.layoutParams as LayoutParams).apply { bottomMargin = if (v > 0) v + dpi(14f) else dpi(96f) }
            show()
        }
    private var said: String? = null   // for a moment, whatever the hands do
    private val timer = Handler(Looper.getMainLooper())   // (a view's own waits until it is attached)
    private val unsay = Runnable {
        said = null
        show()
    }

    init {
        addView(frame, LayoutParams(-1, -1))
        addView(row, LayoutParams(-2, -2, Gravity.CENTER))
        addView(words, LayoutParams(-2, -2, Gravity.CENTER_HORIZONTAL or Gravity.BOTTOM).apply { bottomMargin = dpi(96f) })
        record = RecordState.Off
    }

    private fun str(id: Int, vararg args: Any) = context.getString(id, *args)
    private fun pill() = GradientDrawable().apply {
        cornerRadius = dp(42f)
        setColor(Color.argb(225, 20, 22, 26))
        setStroke(dpi(1f), Skin.STROKE)
    }

    /** The hands hold the screen ([mode] 1: moving it, 2: resizing it), or have let it go (0). */
    fun held(mode: Int, deg: Float, m: Float) {
        if (mode != 0 && mode != grab) {
            click()
            if (mode == 1) s.learnedMove++ else s.learnedSize++
        }
        grab = mode
        size = str(R.string.vr_held, deg.roundToInt(), m)
        show()
    }

    /** The palm's menu, what is chosen on it, and whether a hand is about to take hold of the screen. */
    fun hands(palm: Palm, choice: PalmChoice, near: Int) {
        if ((palm == Palm.PRESSED && this.palm < Palm.PRESSED) || (palm == Palm.OPEN && choice != this.choice)) click()
        this.palm = palm
        this.choice = choice
        this.near = near
        show()
    }

    /** The palm's menu was let go on [what]. */
    fun chosen(what: PalmChoice) {
        click()
        if (what == PalmChoice.MENU) s.learnedMenu++ else s.learnedRow++
        when (what) {
            PalmChoice.CENTER -> say(R.string.hand_centered)
            PalmChoice.RECORD -> say(when (record) {
                is RecordState.Recording -> R.string.hand_saving
                is RecordState.Ready -> R.string.hand_recording
                else -> R.string.hand_no_video
            })
            else -> {}
        }
    }

    /** How the app is worked without its menu: as that closes, until it is known. */
    fun tips(controllers: Boolean) {
        if (controllers) {
            if (s.learnedButtons++ < LEARNED) say(R.string.hand_tips_buttons, TIPS_MS)
        } else if (s.learnedMenu < LEARNED || (s.hands && s.learnedMove < LEARNED)) {
            say(if (s.hands) R.string.hand_tips else R.string.hand_tips_menu, TIPS_MS)
        }
    }

    private fun say(id: Int, ms: Long = 1500) {
        said = str(id)
        timer.removeCallbacks(unsay)
        timer.postDelayed(unsay, ms)
        show()
    }

    private fun show() {
        // a gesture under way comes before what was said last
        val text = when {
            grab != 0 -> size
            palm == Palm.OPEN -> str(if (choice == PalmChoice.NOTHING) R.string.hand_cancel else R.string.hand_let_go)
            palm != Palm.AWAY -> str(if (s.learnedMenu < LEARNED || s.learnedRow == 0) R.string.hand_palm_more else R.string.hand_palm)
            near == 2 && s.learnedMove < LEARNED -> str(R.string.hand_keep)
            said != null -> said
            panel > 0 && s.learnedPanel < LEARNED -> str(R.string.hand_panel)
            near == 1 && s.learnedMove < LEARNED -> str(R.string.hand_raised)
            near == 1 && s.learnedSize == 0 -> str(R.string.hand_raised_both)
            else -> null
        }
        // (each only where it changes: anything set here has the whole overlay drawn again)
        if (text != null && words.text.toString() != text) words.text = text
        words.show(text != null)
        val solid = grab != 0
        if (solid || near == 2) frame.background = GradientDrawable().apply {
            cornerRadius = dp(12f)
            setStroke(dpi(if (solid) 5f else 3f), if (solid) Skin.ACCENT else Color.argb(150, 255, 255, 255))
        }
        frame.show(solid || near == 2)
        row.show(palm == Palm.OPEN)
        if (palm == Palm.OPEN) cells.forEachIndexed { i, cell ->
            val on = i == choice.ordinal
            cell.setTextColor(if (on) Skin.ON_LIGHT else Skin.TEXT)
            cell.background = if (on) GradientDrawable().apply {
                cornerRadius = dp(36f)
                setColor(Skin.TEXT)
            } else null
        }
    }

    private fun View.show(on: Boolean) {
        val v = if (on) VISIBLE else GONE
        if (visibility != v) visibility = v
    }

    companion object {
        /** A gesture made this often is known. */
        const val LEARNED = 3
        private const val TIPS_MS = 9000L

        /** The headset's own key click, where it has one. */
        fun clicks(ctx: Context): () -> Unit {
            val audio = ctx.getSystemService(AudioManager::class.java)
            audio?.loadSoundEffects()
            return { audio?.playSoundEffect(AudioManager.FX_KEYPRESS_STANDARD, 0.6f) }
        }
    }
}
