package com.fpvdroid.app

import android.app.Activity
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageInstaller
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.concurrent.Executors

/**
 * The app's own updates, from this repository's rolling release (.github/workflows/quest.yml): version.json says which
 * build is there and its APK's SHA-256. It looks once as the app starts, and downloads and installs only when the button
 * is pressed. Android asks the wearer to confirm, and refuses an APK signed with another key than this one's.
 * Main thread, but for [work].
 */
class Updater(private val app: Activity, private val log: (String) -> Unit, private val changed: () -> Unit) {
    private companion object {
        const val RELEASE = "https://github.com/dethdonald/fpvQUEST/releases/download/quest-latest"
        const val ACTION = "com.fpvdroid.app.UPDATE_STATUS"
        const val LARGEST = 200L shl 20
    }

    private class Found(val build: Long, val sha256: String)

    private val main = Handler(Looper.getMainLooper())
    private val work = Executors.newSingleThreadExecutor()
    private val here = app.packageManager.getPackageInfo(app.packageName, 0).longVersionCode - QUEST_CODE_BASE
    private var found: Found? = null
    private var gone = false
    /** Set while the DVR runs: an update ends the app. */
    var recording = false

    var row = AppUpdate(app.getString(R.string.update_checking), app.getString(R.string.update_check), false)
        private set(v) {
            if (field == v) return
            field = v
            changed()
        }

    private val status = object : BroadcastReceiver() {
        override fun onReceive(ctx: Context, i: Intent) = installed(i)
    }

    init {
        val filter = IntentFilter(ACTION)
        if (Build.VERSION.SDK_INT >= 33) app.registerReceiver(status, filter, Context.RECEIVER_NOT_EXPORTED)
        else @Suppress("UnspecifiedRegisterReceiverFlag") app.registerReceiver(status, filter)
        if (here > 0) check() else say(R.string.update_local, R.string.update_check, false)
    }

    fun close() {
        gone = true
        app.unregisterReceiver(status)
        work.shutdownNow()
    }

    fun press(from: Activity) {
        val f = found
        when {
            f == null -> check()
            recording -> say(R.string.update_recording, R.string.update_button)
            !app.packageManager.canRequestPackageInstalls() -> {
                say(R.string.update_allow, R.string.update_button)
                runCatching {
                    from.startActivity(Intent(ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${app.packageName}")))
                }.onFailure { failed(it) }
            }
            else -> download(f)
        }
    }

    private fun say(words: Int, button: Int, pressable: Boolean = true, vararg with: Any) {
        row = AppUpdate(app.getString(words, *with), app.getString(button), pressable)
    }

    private fun failed(e: Throwable) {
        log("update: $e")
        say(R.string.update_failed, if (found == null) R.string.update_check else R.string.update_button, true, e.message ?: e.javaClass.simpleName)
    }

    private fun later(what: () -> Unit) = main.post { if (!gone) what() }

    private fun check() {
        say(R.string.update_checking, R.string.update_check, false)
        work.execute {
            val r = runCatching {
                val j = JSONObject(open("$RELEASE/version.json").inputStream.use { it.readBytes().decodeToString() })
                Found(j.getLong("build"), j.getString("sha256").lowercase())
            }
            later {
                r.onSuccess {
                    found = it.takeIf { f -> f.build > here }
                    if (found != null) say(R.string.update_available, R.string.update_button, true, it.build, here)
                    else say(R.string.update_none, R.string.update_check, true, here)
                    log("update: build $here here, ${it.build} on GitHub")
                }.onFailure {
                    log("update: $it")
                    say(R.string.update_no_check, R.string.update_check)
                }
            }
        }
    }

    private fun open(url: String): HttpURLConnection = (URL(url).openConnection() as HttpURLConnection).apply {
        connectTimeout = 10_000
        readTimeout = 20_000
        useCaches = false
        if (responseCode != 200) error("HTTP $responseCode")
    }

    private fun download(f: Found) {
        say(R.string.update_downloading, R.string.update_button, false, 0)
        work.execute {
            val apk = File(app.cacheDir, "update.apk")
            val r = runCatching {
                val http = open("$RELEASE/fpvquest.apk")
                val all = http.contentLengthLong
                val sha = MessageDigest.getInstance("SHA-256")
                var got = 0L
                var told = 0
                http.inputStream.use { from ->
                    apk.outputStream().use { to ->
                        val b = ByteArray(1 shl 16)
                        while (true) {
                            val n = from.read(b)
                            if (n < 0) break
                            got += n
                            check(got <= LARGEST) { "the file is too large" }
                            sha.update(b, 0, n)
                            to.write(b, 0, n)
                            val percent = if (all > 0) (got * 100 / all).toInt() else 0
                            if (percent >= told + 5) {
                                told = percent
                                later { say(R.string.update_downloading, R.string.update_button, false, percent) }
                            }
                        }
                    }
                }
                val have = sha.digest().joinToString("") { "%02x".format(it) }
                // (also when a newer build was published between the two files: looking again finds it)
                check(have == f.sha256) { "the download does not match, check again" }
                install(apk)
            }
            apk.delete()
            later {
                r.onSuccess { say(R.string.update_confirm, R.string.update_button) }.onFailure {
                    found = null
                    failed(it)
                }
            }
        }
    }

    private fun install(apk: File) {
        val installer = app.packageManager.packageInstaller
        val p = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
        p.setAppPackageName(app.packageName)
        p.setSize(apk.length())
        val id = installer.createSession(p)
        installer.openSession(id).use { s ->
            s.openWrite("fpvquest", 0, apk.length()).use { to ->
                apk.inputStream().use { it.copyTo(to) }
                s.fsync(to)
            }
            // mutable: the installer adds its answer to it
            s.commit(PendingIntent.getBroadcast(app, id, Intent(ACTION).setPackage(app.packageName),
                PendingIntent.FLAG_UPDATE_CURRENT or if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0).intentSender)
        }
    }

    private fun installed(i: Intent) {
        val said = i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)
        when (val code = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
            PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                @Suppress("DEPRECATION") val ask = i.getParcelableExtra<Intent>(Intent.EXTRA_INTENT) ?: return
                runCatching { app.startActivity(ask.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }.onFailure { failed(it) }
            }
            PackageInstaller.STATUS_SUCCESS -> log("update: installed")   // (the app has ended by then)
            PackageInstaller.STATUS_FAILURE_ABORTED -> check()            // not confirmed: back to the offer
            else -> {
                log("update: status $code, $said")
                if (code == PackageInstaller.STATUS_FAILURE_CONFLICT || said?.contains("UPDATE_INCOMPATIBLE") == true)
                    say(R.string.update_other_key, R.string.update_button)
                else say(R.string.update_failed, R.string.update_button, true, said ?: "$code")
            }
        }
    }
}
