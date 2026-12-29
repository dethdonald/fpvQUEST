package com.fpvdroid.app

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import kotlin.math.abs
import kotlin.math.roundToInt

/** A hand at the panel, in native/quest/panel_hand.hpp's order: no panel, no hand at it, one points at it, one pinches. */
enum class PanelHand { OFF, UP, OVER, PRESSED }

/**
 * The settings at hand: low on the headset's screen from when the hands take hold of it, and for a while after. The hand
 * covers a setting and pinches it: a slider follows the hand sideways from where it is, so that a pinch alone changes
 * nothing; a switch turns as the hand lets go. The rest of the settings are in the menu.
 */
@SuppressLint("ViewConstructor")
class QuickPanel(
    ctx: Context, private val s: Settings, private val canCurve: Boolean, private val canPassthrough: Boolean,
    private val click: () -> Unit, private val onChange: () -> Unit, private val onDone: () -> Unit,
    private val onCenter: () -> Unit = {}, private val onMenu: () -> Unit = {},
) : FrameLayout(ctx) {
    /** One setting: a slider from [min] to [max], or with [press] a switch or a button. */
    private inner class Tile(
        title: Int, val min: Float = 0f, val max: Float = 1f, val step: Float = 0.05f, val usable: Boolean = true,
        val get: () -> Float = { 0f }, val set: (Float) -> Unit = {}, val words: () -> String = { "" }, val press: (() -> Unit)? = null,
    ) : FrameLayout(context) {
        val name = label(context, str(title), 15f, Skin.TEXT, medium = true).apply { maxLines = 1 }
        val value = label(context, "", 15f, Skin.TEXT_2).apply { maxLines = 1 }
        val fill = View(context).apply { background = rounded(Skin.ACCENT, dp(3f)) }
        val track = FrameLayout(context).apply {
            background = rounded(Skin.FILL_STRONG, dp(3f))
            addView(fill, LayoutParams(0, -1))
        }

        init {
            contentDescription = str(title)
            setPadding(dpi(14f), dpi(10f), dpi(14f), dpi(12f))
            if (press != null && words().isEmpty()) {
                addView(name, LayoutParams(-2, -2, Gravity.CENTER))
            } else {
                addView(name, LayoutParams(-2, -2, Gravity.START or Gravity.TOP))
                addView(value, LayoutParams(-2, -2, if (press != null) Gravity.START or Gravity.BOTTOM else Gravity.END or Gravity.TOP))
                if (press == null) addView(track, LayoutParams(-1, dpi(6f), Gravity.BOTTOM))
            }
            if (!usable) alpha = 0.35f
        }

        fun show(state: PanelHand) {
            val face = when (state) {
                PanelHand.PRESSED -> Skin.alpha(Skin.ACCENT, 90)
                PanelHand.OVER -> Skin.FILL_STRONG
                else -> Skin.FILL
            }
            background = GradientDrawable().apply {
                cornerRadius = dp(14f)
                setColor(face)
                if (state != PanelHand.UP) setStroke(dpi(2f), if (state == PanelHand.PRESSED) Skin.ACCENT else Skin.TEXT)
            }
            val now = words()
            if (value.text.toString() != now) value.text = now
            if (press == null) {
                val w = (track.width * ((get() - min) / (max - min)).coerceIn(0f, 1f)).roundToInt()
                if (fill.layoutParams.width != w) fill.layoutParams = fill.layoutParams.apply { width = w }
            }
        }
    }

    private val rows = listOf(
        listOf(
            Tile(R.string.vr_passthrough, usable = canPassthrough, words = { str(if (s.passthrough) R.string.quick_on else R.string.quick_off) },
                press = { s.passthrough = !s.passthrough }),
            Tile(R.string.quick_curve, usable = canCurve, get = s::curve, set = { s.curve = it },
                words = { if (s.curve < 0.03f) str(R.string.hs_flat) else percent(s.curve) }),
            Tile(R.string.hs_blur, max = BLUR_MAX, step = 0.01f, get = s::edgeBlur, set = { s.edgeBlur = it }, words = { percent(s.edgeBlur) }),
            Tile(R.string.quick_corners, get = s::vignette, set = { s.vignette = it }, words = { percent(s.vignette) }),
            Tile(R.string.vr_center_button, press = onCenter),
        ),
        listOf(
            Tile(R.string.hs_brightness, min = 0.2f, get = s::lookBrightness, set = { s.lookBrightness = it }, words = { percent(s.lookBrightness) }),
            Tile(R.string.hs_contrast, min = 0.7f, max = 1.5f, get = s::lookContrast, set = { s.lookContrast = it }, words = { percent(s.lookContrast) }),
            Tile(R.string.hs_color, max = 1.6f, get = s::lookColor, set = { s.lookColor = it }, words = { percent(s.lookColor) }),
            Tile(R.string.hand_menu, press = onMenu),
            Tile(R.string.quick_done, press = onDone),
        ),
    )
    private val tiles = rows.flatten()
    private val board = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        background = GradientDrawable().apply {
            cornerRadius = dp(22f)
            setColor(Color.argb(225, 20, 22, 26))
            setStroke(dpi(1f), Skin.STROKE)
        }
        setPadding(dpi(5f), dpi(5f), dpi(5f), dpi(5f))
        for (r in rows) addView(LinearLayout(ctx).apply {
            for (t in r) addView(t, LinearLayout.LayoutParams(dpi(174f), dpi(66f)).apply { setMargins(dpi(4f), dpi(4f), dpi(4f), dpi(4f)) })
        })
    }
    private val dot = View(ctx).apply {
        background = GradientDrawable().apply {
            shape = GradientDrawable.OVAL
            setColor(Skin.TEXT)
            setStroke(dpi(2f), Skin.PANEL)
        }
        visibility = GONE
    }

    private var state = PanelHand.OFF
    private var held: Tile? = null      // the setting under the pinch, and where the hand and it were then
    private var heldU = 0f
    private var heldValue = 0f
    private var slid = false

    init {
        addView(board, LayoutParams(-2, -2, Gravity.CENTER_HORIZONTAL or Gravity.BOTTOM).apply { bottomMargin = dpi(14f) })
        addView(dot, LayoutParams(dpi(16f), dpi(16f)))
        visibility = INVISIBLE   // laid out all the same: the scene is told where it is (place)
    }

    private fun str(id: Int, vararg args: Any) = context.getString(id, *args)
    private fun percent(v: Float) = str(R.string.percent, (v * 100).roundToInt())

    /** Where the panel is on the screen: left, top, right, bottom, 0..1. Null: not laid out yet. */
    fun place(): FloatArray? = if (width <= 0 || height <= 0 || board.width <= 0) null else
        floatArrayOf(board.left / width.toFloat(), board.top / height.toFloat(), board.right / width.toFloat(), board.bottom / height.toFloat())

    /** How far the panel reaches up from the screen's bottom (pixels). */
    val reach get() = height - board.top
    val up get() = state != PanelHand.OFF

    /** The hand at the panel is [now], and points at [u], [v] of the screen (0..1). */
    fun hand(now: PanelHand, u: Float, v: Float) {
        val was = state
        state = now
        if (now == PanelHand.OFF) {
            held = null
            if (visibility == VISIBLE) visibility = INVISIBLE
            return
        }
        if (visibility != VISIBLE) visibility = VISIBLE
        val x = u * width
        val y = v * height
        val over = if (now < PanelHand.OVER) null else tileAt(x, y)
        if (now == PanelHand.PRESSED && was != PanelHand.PRESSED) {
            held = over
            heldU = u
            slid = false
            over?.let {
                heldValue = it.get()
                click()
            }
        }
        val t = held
        if (now == PanelHand.PRESSED && t != null && t.press == null) {
            slid = slid || abs(u - heldU) > SLACK
            // from the slack on, so that the value does not jump by it
            val by = if (slid) u - heldU - (if (u > heldU) SLACK else -SLACK) else 0f
            val to = (((heldValue + by / TRAVEL * (t.max - t.min)) / t.step).roundToInt() * t.step).coerceIn(t.min, t.max)
            if (slid && abs(to - t.get()) > t.step / 4) {
                t.set(to)
                onChange()
            }
        }
        if (now != PanelHand.PRESSED && was == PanelHand.PRESSED && t != null) {
            held = null
            if (t.press != null) {
                if (over === t) {          // let go on it; slid off it, nothing
                    t.press.invoke()
                    if (t.words().isNotEmpty()) onChange()
                    click()
                }
            } else if (slid) {
                s.learnedPanel++
            }
        }
        for (each in tiles) each.show(when {
            held === each -> PanelHand.PRESSED
            held == null && over === each -> PanelHand.OVER
            else -> PanelHand.UP
        })
        val seen = if (over != null || (now >= PanelHand.OVER && held != null)) VISIBLE else GONE
        if (dot.visibility != seen) dot.visibility = seen
        dot.translationX = x - dot.layoutParams.width / 2f
        dot.translationY = y - dot.layoutParams.height / 2f
    }

    /** The setting a hand points at: the nearest, for it covers what it points at. */
    private fun tileAt(x: Float, y: Float): Tile? = tiles.filter { it.usable }.minByOrNull { t ->
        val row = t.parent as View
        val l = board.left + row.left + t.left.toFloat()
        val top = board.top + row.top + t.top.toFloat()
        maxOf(l - x, x - l - t.width, 0f) + maxOf(top - y, y - top - t.height, 0f)
    }?.takeIf { x > board.left - dp(20f) && x < board.right + dp(20f) && y > board.top - dp(12f) && y < board.bottom + dp(12f) && under(it, x, y) }

    // (a setting that cannot be used here is not its neighbour's to be pressed by)
    private fun under(t: Tile, x: Float, y: Float) = tiles.none { !it.usable && it !== t && (it.parent as View).let { row ->
        x > board.left + row.left + it.left && x < board.left + row.left + it.right && y > board.top + row.top + it.top && y < board.top + row.top + it.bottom
    } }

    companion object {
        const val BLUR_MAX = 0.3f
        /** The hand's way from a slider's one end to its other, as a part of the screen's width; and the first of it, not counted. */
        const val TRAVEL = 0.4f
        const val SLACK = 0.008f
    }
}
