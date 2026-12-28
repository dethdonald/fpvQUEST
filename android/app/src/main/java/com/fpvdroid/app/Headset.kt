package com.fpvdroid.app

import kotlin.math.PI
import kotlin.math.max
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
     * [amount] (0..1) on a screen [deg] wide, [m] away, [wide] times 16:9's width; the eyes' own places ([eyes]) have
     * them [apart] already (m). */
    fun eyeShift(view: ViewOpts, amount: Float, deg: Float, m: Float, wide: Float = 1f, apart: Float = 0f): Float {
        val width = pictureWidthM(view, deg, m) * wide
        if (!(width > 0)) return 0f
        val more = min(amount.coerceIn(0f, 1f) * DEPTH_DEG * PI.toFloat() / 180 * m, APART_MAX_M - max(0f, apart))
        return (more / 2 / width).coerceIn(0f, 0.05f)
    }

    fun eyeShift(s: Settings): Float = eyeShift(ViewOpts(s.aspect, s.fit, 1f), s.depthAmount, s.screenDeg, s.screenM,
        s.stretchW, eyes(s).let { it[3] - it[0] })

    /**
     * Each eye's own place on the screen, for native/quest: right and up (m) and size, the left eye's and the right's,
     * from the degrees they are set in. The two are never set further apart than [APART_MAX_M]: that would have the eyes
     * turn outward.
     */
    fun eyes(s: Settings) = eyes(s.leftX, s.leftY, s.leftSize, s.rightX, s.rightY, s.rightSize, s.screenM)

    fun eyes(leftX: Float, leftY: Float, leftSize: Float, rightX: Float, rightY: Float, rightSize: Float, m: Float): FloatArray {
        fun metres(deg: Float) = m * tan(deg * PI.toFloat() / 180)
        val over = max(0f, metres(rightX) - metres(leftX) - APART_MAX_M) / 2
        return floatArrayOf(metres(leftX) + over, metres(leftY), leftSize, metres(rightX) - over, metres(rightY), rightSize)
    }
}

/** How the screen is set up: what a preset sets, and what Custom keeps. */
data class ScreenSetup(
    val deg: Float = Headset.SIZE, val m: Float = Headset.DISTANCE, val curve: Float = 0f, val wide: Float = 1f,
    val high: Float = 1f, val yaw: Float = 0f, val pitch: Float = 0f, val mask: Float = 0f, val vignette: Float = 0f,
    val passthrough: Boolean = false, val blur: Float = 0f,
) {
    fun kept() = listOf(deg, m, curve, wide, high, yaw, pitch, mask, vignette, if (passthrough) 1f else 0f, blur).joinToString(" ")

    fun to(s: Settings) {
        s.screenDeg = deg
        s.screenM = m
        s.curve = curve
        s.stretchW = wide
        s.stretchH = high
        s.screenYaw = yaw
        s.screenPitch = pitch
        s.edgeMask = mask
        s.vignette = vignette
        s.passthrough = passthrough
        s.edgeBlur = blur
    }

    companion object {
        fun of(s: Settings) = ScreenSetup(s.screenDeg, s.screenM, s.curve, s.stretchW, s.stretchH, s.screenYaw, s.screenPitch,
            s.edgeMask, s.vignette, s.passthrough, s.edgeBlur)

        /** What [kept] wrote; null: nothing, or not that. */
        fun from(kept: String): ScreenSetup? {
            val v = kept.split(' ').mapNotNull { it.toFloatOrNull() }.filter { it.isFinite() }
            // (10: from before the blurred edge)
            return if (v.size !in 10..11) null else ScreenSetup(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9] != 0f, v.getOrElse(10) { 0f })
        }
    }
}

/** The screen's presets, in the menu's order. A 4:3 picture takes three quarters of the screen's width. */
enum class ScreenPreset(val label: Int, val setup: ScreenSetup?) {
    TRADITIONAL(R.string.hs_traditional, ScreenSetup()),
    IMMERSIVE(R.string.hs_immersive, ScreenSetup(deg = 85f, curve = 0.35f)),
    COMPACT(R.string.hs_compact, ScreenSetup(deg = 40f)),
    CUSTOM(R.string.hs_custom, null);

    companion object {
        /** The one the settings are: Custom as soon as anything of it has been changed. */
        fun of(s: Settings) = ScreenSetup.of(s).let { now -> entries.firstOrNull { it.setup == now } ?: CUSTOM }

        fun choose(p: ScreenPreset, s: Settings) {
            if (of(s) == CUSTOM) s.customScreen = ScreenSetup.of(s).kept()
            (p.setup ?: ScreenSetup.from(s.customScreen))?.to(s)
        }
    }
}
