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
@Config(sdk = [35], qualifiers = "w960dp-h600dp-land-xhdpi")
class HeadsetPageTest {
    private class Heard : MenuView.Listener {
        var views = 0
        var centered = 0
        override fun onTune() {}
        override fun onScan() {}
        override fun onRecord() {}
        override fun onView() { views++ }
        override fun onPicture() {}
        override fun onSignal() {}
        override fun onPeek(on: Boolean) {}
        override fun onStatusAction() {}
        override fun onClose() {}
        override fun onCenter() { centered++ }
        override val update get() = AppUpdate("Build 9 is available. You have build 8", "Update")
    }

    private val heard = Heard()
    private val activity = Robolectric.buildActivity(MenuScreenshotTest.MenuActivity::class.java).setup().get()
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

    private fun shoot(name: String, v: View, w: Int, h: Int) {
        v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(h, if (h > 0) View.MeasureSpec.EXACTLY else View.MeasureSpec.UNSPECIFIED))
        v.layout(0, 0, v.measuredWidth, v.measuredHeight)
        val b = Bitmap.createBitmap(v.measuredWidth, v.measuredHeight, Bitmap.Config.ARGB_8888)
        b.eraseColor(0xff101216.toInt())
        v.draw(Canvas(b))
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
        shoot("headset-menu", menu, (960 * d).roundToInt(), (600 * d).roundToInt())
        for ((i, n) in listOf("screen", "eyes", "comfort", "control", "app").withIndex()) {
            page.show(i)
            shoot("headset-$n", page.page, (700 * d).roundToInt(), 0)
        }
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
