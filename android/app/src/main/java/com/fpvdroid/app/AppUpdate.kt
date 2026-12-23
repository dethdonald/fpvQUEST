package com.fpvdroid.app

/** The row for a newer version of the app: what it says and its button. Only a build that updates itself has one. */
data class AppUpdate(val words: String, val button: String, val pressable: Boolean = true)
