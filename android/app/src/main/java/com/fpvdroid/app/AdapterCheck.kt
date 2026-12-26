package com.fpvdroid.app

import android.content.Context
import android.hardware.usb.UsbDevice

/**
 * What the headset's Adapter section says ([HeadsetPage]): whether a Wi-Fi adapter the app can use is plugged in, and if
 * not, what is and what to do. [plugged]: a line for everything on the USB port. [button]: what pressing it does.
 */
data class AdapterCheck(val tone: Tone, val title: String, val words: String, val plugged: String, val button: String) {
    companion object {
        /** The adapters of res/xml/device_filter.xml by name (AdapterCheckTest holds the two lists together). */
        val NAMES: Map<Pair<Int, Int>, String> = linkedMapOf(
            (0x2357 to 0x0115) to "TP-Link Archer T4U v3",
            (0x2357 to 0x0116) to "TP-Link Archer T5U Plus",
            (0x2357 to 0x012d) to "TP-Link Archer T3U",
            (0x2357 to 0x0138) to "TP-Link Archer T3U Plus",
            (0x0bda to 0xb812) to "Realtek RTL8812BU",
        )
        /** The one nobody has tried yet (device_filter.xml). */
        val UNTESTED = 0x2357 to 0x0116
        /** Some Realtek adapters first show up as a small disk with their Windows driver on it. */
        private val DRIVER_DISK = 0x0bda to 0x1a2b
        private const val NAME_MAX = 40

        private val UsbDevice.ids get() = vendorId to productId

        fun of(ctx: Context, link: UsbLink): AdapterCheck {
            fun str(id: Int, vararg args: Any) = if (args.isEmpty()) ctx.getString(id) else ctx.getString(id, *args)
            val devices = link.devices()
            val adapter = devices.firstOrNull(link::ours)
            val name = adapter?.let { NAMES[it.ids] } ?: str(R.string.adapter_unnamed)
            /** The device's own word for itself is anything at all: one short line of it. */
            fun called(d: UsbDevice) = NAMES[d.ids]
                ?: d.productName?.filterNot(Char::isISOControl)?.trim()?.take(NAME_MAX)?.ifEmpty { null } ?: str(R.string.adapter_unknown)
            val plugged = devices.sortedByDescending(link::ours).joinToString("\n") { d ->
                str(if (link.ours(d)) R.string.adapter_line_yes else R.string.adapter_line_no, called(d),
                    "%04x:%04x".format(java.util.Locale.ROOT, d.vendorId, d.productId))
            }.ifEmpty { str(R.string.adapter_nothing) }
            fun says(tone: Tone, title: Int, words: String, button: Int = R.string.adapter_again) =
                AdapterCheck(tone, str(title), words, plugged, str(button))
            return when (link.state) {
                UsbLink.State.RUNNING -> says(Tone.LIVE, R.string.adapter_ready, str(R.string.adapter_ready_detail, name))
                UsbLink.State.PERMISSION -> says(Tone.WARN, R.string.adapter_allow, str(R.string.adapter_allow_detail, name))
                UsbLink.State.DENIED ->
                    says(Tone.WARN, R.string.adapter_denied, str(R.string.adapter_denied_detail, name), R.string.status_denied_action)
                UsbLink.State.SWITCHING, UsbLink.State.OPENING, UsbLink.State.REOPENING ->
                    says(Tone.BUSY, R.string.adapter_starting, str(R.string.adapter_starting_detail, name))
                UsbLink.State.USB2 -> says(Tone.WARN, R.string.adapter_usb2, str(R.string.adapter_usb2_detail, name))
                UsbLink.State.WAITING, UsbLink.State.FAILED ->
                    says(Tone.ERROR, R.string.adapter_trouble, str(R.string.adapter_trouble_detail, name, link.message))
                UsbLink.State.NO_ADAPTER -> when {
                    adapter != null -> says(Tone.BUSY, R.string.adapter_starting, str(R.string.adapter_starting_detail, name))
                    devices.isEmpty() -> says(Tone.IDLE, R.string.adapter_none, str(R.string.adapter_none_detail))
                    devices.any { it.ids == DRIVER_DISK } -> says(Tone.WARN, R.string.adapter_wrong, str(R.string.adapter_disk_detail))
                    else -> says(Tone.WARN, R.string.adapter_wrong, str(R.string.adapter_wrong_detail))
                }
            }
        }
    }
}
