package com.fpvdroid.app

import com.fpvdroid.app.UsbLink.State
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** What the Adapter section says ([AdapterCheck]) of what is plugged in, with the app running. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], qualifiers = AppHarness.PHONE, shadows = [RecordingUsbManager::class])
class AdapterCheckTest : AppHarness() {
    private val check get() = activity.adapterCheck!!
    private fun text(id: Int) = activity.getString(id)

    @Test fun namesAreTheListTheAppOpens() {
        launch()
        assertEquals(usbFilterIds(activity.resources), AdapterCheck.NAMES.keys)
    }

    @Test fun nothingThenAnAdapter() {
        launch()
        assertEquals(text(R.string.adapter_none), check.title)
        assertEquals(text(R.string.adapter_nothing), check.plugged)
        val d = adapter(pid = 0x0138)
        plug(d)
        assertEquals(State.RUNNING, link.state)
        assertEquals(text(R.string.adapter_ready), check.title)
        assertEquals(Tone.LIVE, check.tone)
        assertTrue(check.words, "TP-Link Archer T3U Plus" in check.words)
        assertTrue(check.plugged, "2357:0138" in check.plugged)
        unplug(d)
        settle()
        assertEquals(text(R.string.adapter_none), check.title)
    }

    @Test fun anotherAdapterIsNamedAndNotOpened() {
        launch()
        val other = adapter(pid = 0x0120)
        plug(other)
        assertEquals(State.NO_ADAPTER, link.state)
        assertEquals(text(R.string.adapter_wrong), check.title)
        assertEquals(text(R.string.adapter_wrong_detail), check.words)
        assertEquals(activity.getString(R.string.adapter_line_no, "802.11ac NIC", "2357:0120"), check.plugged)
        assertEquals(0, fake.count("open"))
        activity.onCheckAdapter()
        settle()
        assertEquals(0, fake.count("open"))
        // a good one beside it is what counts, and comes first
        plug(adapter())
        assertEquals(text(R.string.adapter_ready), check.title)
        assertEquals(2, check.plugged.lines().size)
        assertTrue(check.plugged, "2357:0115" in check.plugged.lines().first())
    }

    @Test fun driverDisk() {
        launch()
        plug(adapter(vid = 0x0bda, pid = 0x1a2b))
        assertEquals(text(R.string.adapter_disk_detail), check.words)
    }

    @Test fun refusedThenAskedAgain() {
        launch()
        plug(adapter(), permission = false)
        assertEquals(text(R.string.adapter_allow), check.title)
        answerPermission(false)
        assertEquals(text(R.string.adapter_denied), check.title)
        assertEquals(text(R.string.status_denied_action), check.button)
        activity.onCheckAdapter()
        assertEquals(2, permissionRequests.size)
        answerPermission(true)
        assertEquals(text(R.string.adapter_ready), check.title)
    }

    /** Pressed while all is well, it leaves the radio alone. */
    @Test fun checkingDoesNotDisturbARunningRadio() {
        plug(adapter(), broadcast = false)
        launch()
        activity.onCheckAdapter()
        settle()
        assertEquals(State.RUNNING, link.state)
        assertEquals(1, fake.count("open"))
        assertEquals(0, fake.count("close"))
    }
}
