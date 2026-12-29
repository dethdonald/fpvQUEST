package com.fpvdroid.app

import android.annotation.SuppressLint
import android.content.Context
import android.widget.LinearLayout

/**
 * Along the bottom of a headset's menu, on every tab: what is wanted most, large and always in the same place, as the
 * headsets' video players have their controls under the picture.
 */
@SuppressLint("ViewConstructor")
class HeadsetBar(ctx: Context, private val s: Settings, private val on: MenuView.Listener, scan: () -> Unit,
                 /** The view settings have changed from here. */
                 private val changed: () -> Unit) : LinearLayout(ctx) {
    private fun str(id: Int) = context.getString(id)
    private fun button(words: Int, primary: Boolean = false, act: () -> Unit) = PillButton(context, str(words), primary).apply {
        textSize = 15f
        maxLines = 1
        setPadding(dpi(6f), 0, dpi(6f), 0)
        setOnClickListener { act() }
        this@HeadsetBar.addView(this, LayoutParams(0, -1, 1f).apply { if (this@HeadsetBar.childCount > 0) marginStart = dpi(GAP_DP) })
    }

    private val watch = button(R.string.bar_watch, primary = true) { on.onClose() }
    private val scan = button(R.string.scan) { scan() }
    private val center = button(R.string.vr_center_button) { on.onCenter() }
    private val record = button(R.string.record) { on.onRecord() }
    private val room = button(R.string.vr_passthrough) {
        s.passthrough = !s.passthrough
        on.onView()
        changed()
    }

    fun render(st: MenuState) {
        scan.isEnabled = st.radioReady && !st.scanning
        scan.say(if (st.scanning) R.string.scan_running else R.string.scan)
        record.isEnabled = st.record is RecordState.Ready || st.record is RecordState.Recording
        record.say(if (st.record is RecordState.Recording) R.string.vr_record_stop else R.string.record)
        room.say(if (s.passthrough) R.string.bar_room_off else R.string.bar_room_on)
    }

    private fun PillButton.say(id: Int) = str(id).let { if (text.toString() != it) text = it }

    companion object {
        const val HEIGHT_DP = 52f
        const val GAP_DP = 10f
        /** The space between the menu and the bar. */
        const val ABOVE_DP = 12f
    }
}
