package com.fpvdroid.app

import android.annotation.SuppressLint
import android.content.Context
import android.view.Gravity
import android.view.View
import android.widget.LinearLayout
import android.widget.TextView
import kotlin.math.abs
import kotlin.math.roundToInt

/** A [Slider] between two buttons that go a step at a time: a drag at arm's length is too coarse for a last half degree. */
@SuppressLint("ViewConstructor")
class Stepper(
    ctx: Context, private val min: Float, private val max: Float, value: Float, detent: Float, private val step: Float,
    fromDetent: Boolean, private val onChange: (Float) -> Unit,
) : LinearLayout(ctx) {
    private val slider = Slider(ctx, min, max, value, detent, fromDetent) { v, _ -> onChange(v) }

    init {
        gravity = Gravity.CENTER_VERTICAL
        fun button(sign: String, by: Float) = PillButton(ctx, sign).apply { setOnClickListener { go(by) } }
        addView(button("\u2212", -step), LayoutParams(dpi(64f), dpi(52f)))
        addView(slider, LayoutParams(0, dpi(52f), 1f))
        addView(button("+", step), LayoutParams(dpi(64f), dpi(52f)))
        layoutParams = LayoutParams(dpi(350f), -2)
    }

    /** To the next whole step that way. */
    private fun go(by: Float) {
        val at = slider.value / step
        val whole = if (abs(at - at.roundToInt()) < 0.01f) at.roundToInt() + (if (by > 0) 1 else -1)
        else if (by > 0) kotlin.math.ceil(at).toInt() else kotlin.math.floor(at).toInt()
        val to = (whole * step).coerceIn(min, max)
        if (to == slider.value) return
        slider.set(to)
        onChange(to)
    }

    fun name(title: String) {
        slider.label = title
        getChildAt(0).contentDescription = "$title \u2212"
        getChildAt(2).contentDescription = "$title +"
    }
}

/**
 * The View tab on a headset (the Quest build), in place of the phone's: a row of sections, one shown at a time. The
 * picture is beside the menu, and every change is on it at once.
 */
class HeadsetPage(internal val page: LinearLayout, private val s: Settings, private val on: MenuView.Listener,
                  /** The picture's shape has changed: the menu's preview takes it. */
                  private val reshaped: () -> Unit) {
    private enum class Section(val label: Int) {
        SCREEN(R.string.hs_screen), ALIGN(R.string.hs_align), COMFORT(R.string.hs_comfort), CONTROL(R.string.hs_control),
        ADAPTER(R.string.hs_adapter), APP(R.string.hs_app)
    }

    private val ctx = page.context
    private var section = Section.SCREEN
    private val body = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val tabs = Segmented(ctx, Section.entries.map { str(it.label) }, 0, ::open)
    private var presets: Segmented? = null
    private var updateRow: SettingRow? = null
    private var updateButton: PillButton? = null
    private var adapterRow: SettingRow? = null
    private var adapterButton: PillButton? = null
    private var pluggedRow: SettingRow? = null
    private var looking = false   // the Adapter section's button has just been pressed

    init {
        page.addView(tabs, LinearLayout.LayoutParams(-1, page.dpi(48f)).apply { bottomMargin = page.dpi(8f) })
        page.addView(body, LinearLayout.LayoutParams(-1, -2))
        build()
    }

    private fun str(id: Int) = ctx.getString(id)
    private fun str(id: Int, vararg args: Any) = ctx.getString(id, *args)

    /** What the app says of the adapter and of its own updates, as it changes. */
    fun render() {
        adapterRow?.let(::showAdapter)
        val u = on.update ?: return
        updateRow?.detailView?.text = u.words
        updateButton?.let {
            it.text = u.button
            it.isEnabled = u.pressable
        }
    }

    internal fun show(at: Int) {
        tabs.select(at, animate = false)
        open(at)
    }

    private fun open(at: Int) {
        section = Section.entries[at]
        build()
    }

    /** The section's rows afresh, from the settings as they stand (a preset, a reset or the hands may have set them). */
    fun build() {
        body.removeAllViews()
        presets = null
        updateRow = null
        updateButton = null
        adapterRow = null
        adapterButton = null
        pluggedRow = null
        when (section) {
            Section.SCREEN -> screen()
            Section.ALIGN -> align()
            Section.COMFORT -> comfort()
            Section.CONTROL -> control()
            Section.ADAPTER -> adapter()
            Section.APP -> app()
        }
        render()
    }

    private fun changed() {
        presets?.let { if (it.selected != ScreenPreset.of(s).ordinal) it.select(ScreenPreset.of(s).ordinal) }
        on.onView()
    }

    // ------------------------------------------------------------------------------------------ rows
    private fun add(row: View) {
        if (body.childCount > 0) body.addView(divider(ctx))
        body.addView(row)
    }

    private fun row(title: Int, words: String, control: View) = SettingRow(ctx, str(title), words, control).also { add(it) }

    private fun choice(title: Int, words: String, labels: List<Int>, at: Int, width: Float, set: (Int) -> Unit) =
        Segmented(ctx, labels.map(::str), at, set).also {
            it.layoutParams = LinearLayout.LayoutParams(page.dpi(width), page.dpi(48f))
            row(title, words, it)
        }

    private fun toggle(title: Int, words: Int, value: Boolean, set: (Boolean) -> Unit) = row(title, str(words), Toggle(ctx, value) { v ->
        set(v)
        changed()
    })

    private fun button(title: Int, words: Int, press: Int, act: () -> Unit) =
        row(title, str(words), PillButton(ctx, str(press)).apply { setOnClickListener { act() } })

    private fun slider(title: Int, words: (Float) -> String, min: Float, max: Float, step: Float, value: Float, detent: Float,
                       fromDetent: Boolean = false, set: (Float) -> Unit) {
        lateinit var row: SettingRow
        val control = Stepper(ctx, min, max, value, detent, step, fromDetent) { v ->
            set(v)
            row.detailView.text = words(v)
            changed()
        }
        control.name(str(title))
        row = row(title, words(value), control)
    }

    private fun percent(v: Float) = str(R.string.percent, (v * 100).roundToInt())
    private fun degrees(v: Float) = if (abs(v) < 0.05f) str(R.string.hs_degrees_none) else str(R.string.hs_degrees, v)

    // ------------------------------------------------------------------------------------------ sections
    private fun screen() {
        presets = choice(R.string.hs_preset, str(R.string.hs_preset_detail), ScreenPreset.entries.map { it.label },
            ScreenPreset.of(s).ordinal, 400f) { i ->
            ScreenPreset.choose(ScreenPreset.entries[i], s)
            on.onView()
            build()
        }
        val shape = Segmented(ctx, listOf("4:3", "16:9"), if (s.wide) 1 else 0) { i ->
            s.wide = i == 1
            reshaped()
            changed()
        }
        shape.layoutParams = LinearLayout.LayoutParams(page.dpi(180f), page.dpi(48f))
        row(R.string.aspect_ratio, str(R.string.aspect_ratio_detail), shape)
        choice(R.string.scaling, str(R.string.hs_scaling_detail), listOf(R.string.scaling_fit, R.string.scaling_stretch,
            R.string.scaling_crop), s.fit, 260f) { i ->
            s.fit = i
            changed()
        }
        slider(R.string.vr_screen_size, { str(R.string.vr_degrees, it.roundToInt()) }, Headset.SIZE_MIN, Headset.SIZE_MAX, 1f,
            s.screenDeg, Headset.SIZE) { s.screenDeg = it }
        slider(R.string.vr_distance, { str(R.string.vr_metres, it) }, Headset.DISTANCE_MIN, Headset.DISTANCE_MAX, 0.1f,
            s.screenM, Headset.DISTANCE) { s.screenM = it }
        // (the settings have + to the left, in radians)
        slider(R.string.horizontal_offset, ::degrees, -35f, 35f, 0.5f, -Math.toDegrees(s.screenYaw.toDouble()).toFloat(), 0f, true) {
            s.screenYaw = -Math.toRadians(it.toDouble()).toFloat()
        }
        slider(R.string.vertical_offset, ::degrees, -30f, 30f, 0.5f, Math.toDegrees(s.screenPitch.toDouble()).toFloat(), 0f, true) {
            s.screenPitch = Math.toRadians(it.toDouble()).toFloat()
        }
        if (on.canCurve) slider(R.string.hs_curve, { if (it < 0.03f) str(R.string.hs_flat) else percent(it) }, 0f, 1f, 0.05f,
            s.curve, 0f) { s.curve = it }
        slider(R.string.hs_width, ::percent, 0.6f, 1.4f, 0.01f, s.stretchW, 1f, true) { s.stretchW = it }
        slider(R.string.hs_height, ::percent, 0.6f, 1.4f, 0.01f, s.stretchH, 1f, true) { s.stretchH = it }
    }

    private fun align() {
        choice(R.string.hs_pattern, str(R.string.hs_pattern_detail), TestPattern.entries.map { it.label }, s.pattern.ordinal, 300f) { i ->
            s.pattern = TestPattern.entries[i]
            on.onView()
        }
        row(R.string.hs_ipd, str(R.string.hs_ipd_detail), View(ctx).apply { layoutParams = LinearLayout.LayoutParams(0, 0) })
        fun size(v: Float) = str(R.string.hs_percent_fine, v * 100)
        slider(R.string.hs_left_x, ::degrees, -3f, 3f, 0.1f, s.leftX, 0f, true) { s.leftX = it }
        slider(R.string.hs_right_x, ::degrees, -3f, 3f, 0.1f, s.rightX, 0f, true) { s.rightX = it }
        slider(R.string.hs_left_y, ::degrees, -2f, 2f, 0.1f, s.leftY, 0f, true) { s.leftY = it }
        slider(R.string.hs_right_y, ::degrees, -2f, 2f, 0.1f, s.rightY, 0f, true) { s.rightY = it }
        slider(R.string.hs_left_size, ::size, 0.9f, 1.1f, 0.005f, s.leftSize, 1f, true) { s.leftSize = it }
        slider(R.string.hs_right_size, ::size, 0.9f, 1.1f, 0.005f, s.rightSize, 1f, true) { s.rightSize = it }
        button(R.string.hs_align_reset, R.string.hs_align_reset_detail, R.string.hs_reset) {
            s.leftX = 0f
            s.leftY = 0f
            s.leftSize = 1f
            s.rightX = 0f
            s.rightY = 0f
            s.rightSize = 1f
            on.onView()
            build()
        }
    }

    private fun comfort() {
        slider(R.string.hs_brightness, ::percent, 0.2f, 1f, 0.05f, s.lookBrightness, 1f) { s.lookBrightness = it }
        slider(R.string.hs_contrast, ::percent, 0.7f, 1.5f, 0.05f, s.lookContrast, 1f, true) { s.lookContrast = it }
        slider(R.string.hs_black, { if (abs(it) < 0.005f) "0" else str(R.string.hs_signed, it * 100) }, -0.1f, 0.1f, 0.01f, s.lookBlack, 0f, true) { s.lookBlack = it }
        slider(R.string.hs_gamma, { str(R.string.hs_number, it) }, 0.6f, 1.6f, 0.05f, s.lookGamma, 1f, true) { s.lookGamma = it }
        slider(R.string.hs_color, ::percent, 0f, 1.6f, 0.05f, s.lookColor, 1f, true) { s.lookColor = it }
        slider(R.string.hs_mask, ::percent, 0f, 0.15f, 0.01f, s.edgeMask, 0f) { s.edgeMask = it }
        slider(R.string.hs_blur, ::percent, 0f, QuickPanel.BLUR_MAX, 0.01f, s.edgeBlur, 0f) { s.edgeBlur = it }
        slider(R.string.hs_vignette, ::percent, 0f, 1f, 0.05f, s.vignette, 0f) { s.vignette = it }
        fun all(look: Look) {
            s.look = look
            on.onView()
            build()
        }
        button(R.string.hs_easy, R.string.hs_easy_detail, R.string.hs_use) { all(EASY) }
        button(R.string.hs_look_reset, R.string.hs_look_reset_detail, R.string.hs_reset) { all(Look()) }
    }

    private fun control() {
        choice(R.string.hs_moves, str(R.string.hs_moves_detail), listOf(R.string.hs_moves_head, R.string.hs_moves_room),
            if (s.pinned) 1 else 0, 260f) { i ->
            s.pinned = i == 1
            changed()
        }
        button(R.string.vr_center, R.string.vr_center_detail, R.string.vr_center_button) { on.onCenter() }
        toggle(R.string.vr_hands, R.string.vr_hands_detail, s.hands) { s.hands = it }
        toggle(R.string.vr_show_hands, R.string.vr_show_hands_detail, s.showHands) { s.showHands = it }
        button(R.string.hand_guide, R.string.hand_guide_detail, R.string.hand_guide_button) { on.onHandTips() }
        toggle(R.string.vr_passthrough, R.string.vr_passthrough_detail, s.passthrough) { s.passthrough = it }
        toggle(R.string.vr_3d, R.string.vr_3d_detail, s.depth3d) {
            s.depth3d = it
            build()
        }
        if (s.depth3d) slider(R.string.vr_3d_amount, ::percent, 0f, 1f, 0.05f, s.depthAmount, 0.5f) { s.depthAmount = it }
        choice(R.string.info_detail, str(R.string.info_detail_detail), InfoDetail.entries.map { it.label }, s.infoDetail.ordinal, 280f) { i ->
            s.infoDetail = InfoDetail.entries[i]
        }
        row(R.string.hs_buttons, str(R.string.hs_buttons_detail), View(ctx).apply { layoutParams = LinearLayout.LayoutParams(0, 0) })
    }

    private fun adapter() {
        val b = PillButton(ctx, "").apply {
            setOnClickListener {
                // what it finds may be what it said already: a moment of Checking shows that it looked
                looking = true
                on.onCheckAdapter()
                render()
                page.postDelayed({
                    looking = false
                    render()
                }, LOOKING_MS)
            }
        }
        fun words(title: Int, words: String) = row(title, words, View(ctx).apply { layoutParams = LinearLayout.LayoutParams(0, 0) })
        adapterButton = b
        adapterRow = row(R.string.adapter_none, " ", b)
        pluggedRow = words(R.string.adapter_plugged, " ")
        words(R.string.adapter_works, AdapterCheck.NAMES.entries.joinToString("\n") { (ids, name) ->
            if (ids == AdapterCheck.UNTESTED) str(R.string.adapter_untested, name) else name } + "\n" + str(R.string.adapter_works_detail))
    }

    private fun showAdapter(row: SettingRow) {
        val c = on.adapterCheck ?: return
        fun put(v: TextView?, words: String) { if (v != null && v.text.toString() != words) v.text = words }
        put(row.titleView, c.title)
        put(row.detailView, c.words)
        row.titleView.setTextColor(when (c.tone) {
            Tone.LIVE -> Skin.ACCENT
            Tone.WARN -> Skin.WARN
            Tone.ERROR -> Skin.ERROR
            Tone.IDLE, Tone.BUSY -> Skin.TEXT
        })
        put(pluggedRow?.detailView, c.plugged)
        put(adapterButton, if (looking) str(R.string.adapter_checking) else c.button)
        adapterButton?.let { if (it.isEnabled == looking) it.isEnabled = !looking }
    }

    private fun app() {
        val b = PillButton(ctx, "").apply { setOnClickListener { on.onUpdate() } }
        updateButton = b
        updateRow = row(R.string.update_title, str(R.string.update_checking), b)
    }

    companion object {
        private const val LOOKING_MS = 700L
        /** Easy on the eyes: less light, softer, the corners dimmed. */
        val EASY = Look(brightness = 0.75f, contrast = 0.95f, black = 0.01f, vignette = 0.35f)
    }
}
