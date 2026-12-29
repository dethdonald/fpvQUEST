package com.fpvdroid.app

import android.app.Activity

/** The Quest's OpenXR scene (native/quest/quest_jni.cpp). Its thread calls QuestActivity's onXr* methods. */
object QuestXr {
    /** Starts the scene's thread; false if one runs already. */
    @JvmStatic external fun start(activity: Activity): Boolean
    /** Ends the session and joins the thread. */
    @JvmStatic external fun stop()
    @JvmStatic external fun setView(passthrough: Boolean, pinned: Boolean, hands: Boolean, showHands: Boolean, sizeDeg: Float, distanceM: Float,
                                     yaw: Float, pitch: Float, curve: Float, wide: Float, high: Float, eyes: FloatArray, across: Float, down: Float)
    /** The screen straight ahead again: the scene says where it is then (QuestActivity.onXrGrab). */
    @JvmStatic external fun center()
    /** Where the settings at hand are on the screen (0..1), and that they were closed (QuestActivity.onXrPanel). */
    @JvmStatic external fun setPanel(left: Float, top: Float, right: Float, bottom: Float)
    @JvmStatic external fun closePanel()
    /** The picture's rate (0: not known): the headset's refresh follows it. */
    @JvmStatic external fun followVideo(fps: Int)
    /** Known once the scene is made (onXrSurfaces). */
    @JvmStatic external fun passthroughAvailable(): Boolean
    @JvmStatic external fun curveAvailable(): Boolean
    /** Quest controllers are in hand, not bare hands. */
    @JvmStatic external fun controllersHeld(): Boolean
}
