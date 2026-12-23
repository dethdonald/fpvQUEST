package com.fpvdroid.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.PI

/** How far the headset's simple 3D moves the two eyes' pictures ([Headset]): the arithmetic alone. */
class HeadsetTest {
    private val shapes = listOf(ViewOpts(4f / 3, Settings.FIT, 1f), ViewOpts(16f / 9, Settings.FIT, 1f),
        ViewOpts(4f / 3, Settings.STRETCH, 1f), ViewOpts(4f / 3, Settings.CROP, 1f))

    /** The two eyes' skies, this far apart on the screen (m). */
    private fun apart(view: ViewOpts, amount: Float, deg: Float, m: Float): Float {
        val box = pictureBox(16f, 9f, view)
        return 2 * Headset.eyeShift(view, amount, deg, m) * Headset.screenWidthM(deg, m) * (box.right - box.left) / 16
    }

    @Test fun noneOfItIsFlat() = assertEquals(0f, Headset.eyeShift(shapes[0], 0f, Headset.SIZE, Headset.DISTANCE), 0f)

    @Test fun theEyesNeverTurnOutward() {
        for (v in shapes) for (deg in 20..100 step 5) for (dm in 5..50) for (amount in listOf(0.1f, 0.5f, 1f, 7f)) {
            val a = apart(v, amount, deg.toFloat(), dm / 10f)
            assertTrue("$v $deg degrees, ${dm / 10f} m, $amount: $a m", a >= 0 && a <= Headset.APART_MAX_M + 1e-5f)
            assertTrue(Headset.eyeShift(v, amount, deg.toFloat(), dm / 10f) <= 0.05f)   // what the renderer takes
        }
    }

    @Test fun aNearScreenGetsTheWholeAngle() {
        val a = apart(shapes[0], 1f, Headset.SIZE, 1f)
        assertEquals(1.3f * PI.toFloat() / 180, a, 1e-4f)   // the angle it is seen under, 1 m away
        assertEquals(a / 2, apart(shapes[0], 0.5f, Headset.SIZE, 1f), 1e-4f)
    }
}
