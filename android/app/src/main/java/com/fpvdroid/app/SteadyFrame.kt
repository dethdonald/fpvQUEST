package com.fpvdroid.app

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import kotlin.math.hypot
import kotlin.math.max

/**
 * Makes what is in it easier to work with a pinch at arm's length (the headset's menu window). A pinch is not a finger on
 * glass: the hand trembles while it is closed, which a page takes for a scroll, and closing it moves where it points. So:
 * - what a press would work is outlined as the hand points at it;
 * - a press beside a control works the nearest one, and one that slipped off a control as the fingers closed still works it;
 * - a press stays where it began until the hand has clearly moved.
 */
@SuppressLint("ViewConstructor")
class SteadyFrame(ctx: Context) : FrameLayout(ctx) {
    /** Something a press works, and where it is seen here. */
    private class Spot(val view: View, val box: RectF)

    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private var lit: RectF? = null
    private var litRow = false             // ... a whole row of words, which the line goes round
    private var pressed = false
    private val unlight = Runnable { light(null) }

    private class At(val t: Long, val x: Float, val y: Float)
    private val trail = ArrayDeque<At>()   // where the hand pointed, the last moments

    // the press under way: where the hand was as it began, where that was taken to be, and whether it has not moved since
    private var downX = 0f
    private var downY = 0f
    private var toX = 0f
    private var toY = 0f
    private var still = false
    private var slider = false

    private fun light(on: Spot?) {
        if (on?.box == lit) return
        lit = on?.box
        litRow = on?.view is SettingRow
        invalidate()
    }

    public override fun dispatchHoverEvent(e: MotionEvent): Boolean {
        if (e.actionMasked == MotionEvent.ACTION_HOVER_EXIT) {
            postDelayed(unlight, 200)   // (one comes before each press too)
        } else {
            removeCallbacks(unlight)
            trail.addLast(At(e.eventTime, e.x, e.y))
            while (trail.size > 1 && e.eventTime - trail.first().t > TRAIL_MS) trail.removeFirst()
            light(spotAt(e.x, e.y))
        }
        return super.dispatchHoverEvent(e)
    }

    override fun dispatchTouchEvent(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                removeCallbacks(unlight)
                val on = meant(e)
                downX = e.x
                downY = e.y
                toX = e.x
                toY = e.y
                on?.box?.let {   // the nearest place on it, a little in from its edge
                    val dx = minOf(dp(3f), it.width() / 2)
                    val dy = minOf(dp(3f), it.height() / 2)
                    toX = e.x.coerceIn(it.left + dx, it.right - dx)
                    toY = e.y.coerceIn(it.top + dy, it.bottom - dy)
                }
                slider = on?.view is Slider
                still = true
                pressed = true
                light(on)
                invalidate()
            }
            MotionEvent.ACTION_MOVE -> if (still) {
                val dx = e.x - downX
                val dy = e.y - downY
                val far = hypot(dx, dy)
                val slack = dp(if (slider) SLIDER_DP else STILL_DP)
                if (far <= slack) return true
                still = false
                light(null)
                // a page goes on from where it is held; a slider goes to the hand
                if (!slider) {
                    toX -= dx / far * slack
                    toY -= dy / far * slack
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                pressed = false
                postDelayed(unlight, 200)
                invalidate()
            }
        }
        val moved = MotionEvent.obtain(e)
        if (still) moved.setLocation(toX, toY) else moved.offsetLocation(toX - downX, toY - downY)
        return try {
            super.dispatchTouchEvent(moved)
        } finally {
            moved.recycle()
        }
    }

    /** What a press is for: what the hand pointed at just before its fingers closed, if it is still by it; else what is there. */
    private fun meant(e: MotionEvent): Spot? {
        val before = trail.lastOrNull { e.eventTime - it.t >= CLOSING_MS }?.takeIf { e.eventTime - it.t < TRAIL_MS }
        trail.clear()
        if (before != null) spotAt(before.x, before.y)?.let { if (away(it.box, e.x, e.y) <= dp(SLIP_DP)) return it }
        return spotAt(e.x, e.y)
    }

    private fun away(b: RectF, x: Float, y: Float) = hypot(max(max(b.left - x, x - b.right), 0f), max(max(b.top - y, y - b.bottom), 0f))

    /** The control at a point, or the nearest within reach of it; null: none, or something large with places of its own. */
    private fun spotAt(x: Float, y: Float): Spot? {
        val all = ArrayList<Spot>()
        find(this, 0f, 0f, RectF(0f, 0f, width.toFloat(), height.toFloat()), all)
        val (large, small) = all.partition { it.box.height() > dp(LARGE_DP) }
        small.filter { it.box.contains(x, y) }.minByOrNull { it.box.width() * it.box.height() }?.let { return it }
        // (on something large that is worked by place, as the spectrum: just there)
        if (large.any { it.view !is ViewGroup && it.box.contains(x, y) }) return null
        return small.minByOrNull { away(it.box, x, y) }?.takeIf { away(it.box, x, y) <= dp(REACH_DP) }
    }

    private fun find(g: ViewGroup, left: Float, top: Float, clip: RectF, into: MutableList<Spot>) {
        for (i in 0 until g.childCount) {
            val v = g.getChildAt(i)
            if (v.visibility != VISIBLE || v.alpha == 0f) continue
            val l = left + v.left + v.translationX - g.scrollX
            val t = top + v.top + v.translationY - g.scrollY
            val seen = RectF(l, t, l + v.width, t + v.height)
            if (!seen.intersect(clip)) continue
            // (a switch's whole row works it)
            val itsRows = v is Toggle && g is SettingRow
            if (v.isEnabled && !itsRows && (v.isClickable || v is Slider)) {
                if (v is Segmented) for (s in 0 until v.count) {
                    val part = RectF(l + v.width * s / v.count.toFloat(), t, l + v.width * (s + 1) / v.count.toFloat(), t + v.height)
                    if (part.intersect(clip)) into += Spot(v, part)
                } else into += Spot(v, seen)
            }
            if (v is ViewGroup) find(v, l, t, seen, into)
        }
    }

    override fun dispatchDraw(c: Canvas) {
        super.dispatchDraw(c)
        val b = lit ?: return
        paint.color = if (pressed) Skin.ACCENT else Skin.TEXT
        paint.strokeWidth = dp(if (pressed) 3f else 2f)
        val r = minOf(b.height() / 2, dp(if (litRow) 14f else 24f))
        val out = dp(if (litRow) 11f else -1f)
        c.drawRoundRect(b.left - out, b.top + dp(1f), b.right + out, b.bottom - dp(1f), r, r, paint)
    }

    companion object {
        const val STILL_DP = 24f          // a hand that has moved less than this holds still
        private const val SLIDER_DP = 8f  // ... on a slider, which is there to be moved along
        const val REACH_DP = 22f          // a press this far beside a control is for it
        const val SLIP_DP = 16f           // slipped this far off what it pointed at, as the fingers closed
        private const val LARGE_DP = 120f
        private const val CLOSING_MS = 90L
        private const val TRAIL_MS = 500L
    }
}
