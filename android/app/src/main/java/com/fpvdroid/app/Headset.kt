package com.fpvdroid.app

import kotlin.math.PI
import kotlin.math.min
import kotlin.math.tan

/** The Quest build's version codes: this and its build number, which is above any the phone's versions give. */
const val QUEST_CODE_BASE = 100_000L

/** The headset's screen (the Quest build): 16:9, each eye with a picture of its own on it (native/quest). */
object Headset {
    // (native/quest/screen_grab.hpp has these limits too, for the hands)
    /** How wide the screen is in the view (degrees): a 4:3 picture on it takes three quarters of its width. */
    const val SIZE = 55f
    const val SIZE_MIN = 20f
    const val SIZE_MAX = 100f
    /** How far it is (m). */
    const val DISTANCE = 1.2f
    const val DISTANCE_MIN = 0.5f
    const val DISTANCE_MAX = 5f

    /** The simple 3D at its strongest: the sky this much less converged than the screen (degrees). About as much as
     * stays comfortable to look at for long. */
    private const val DEPTH_DEG = 1.3f
    /** ... and the two eyes' skies never further apart than this (m). Past the space between the eyes (from about 55 mm
     * in an adult) they would have to turn outward, which hurts. */
    const val APART_MAX_M = 0.045f

    fun screenWidthM(deg: Float, m: Float): Float = 2 * m * tan(deg * PI.toFloat() / 360)

    /** How wide the picture is on the screen (m), as [view] lays it out. */
    private fun pictureWidthM(view: ViewOpts, deg: Float, m: Float): Float =
        pictureBox(16f, 9f, view).let { it.right - it.left } / 16f * screenWidthM(deg, m)

    /** How far each eye's picture is moved outward at its top, as a fraction of the picture's width, for the 3D
     * [amount] (0..1) on a screen [deg] wide, [m] away. */
    fun eyeShift(view: ViewOpts, amount: Float, deg: Float, m: Float): Float {
        val width = pictureWidthM(view, deg, m)
        if (!(width > 0)) return 0f
        val apart = min(amount.coerceIn(0f, 1f) * DEPTH_DEG * PI.toFloat() / 180 * m, APART_MAX_M)
        return apart / 2 / width
    }

    fun eyeShift(s: Settings): Float = eyeShift(ViewOpts(s.aspect, s.fit, 1f), s.depthAmount, s.screenDeg, s.screenM)
}
