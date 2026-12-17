package dev.orangenative.pack

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Intent
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import dev.orangenative.bridge.NativeOrangeAot
import info.cemu.cemu.R
import java.util.concurrent.Executors

/**
 * Foreground service that executes the Orange Native AOT Build pipeline
 * (RPX -> PIC ARM64 code cache + headless SPIR-V & Vulkan PSO prewarm)
 * while streaming real-time progress to the UI and notification bar.
 */
class OrangePackService : Service() {
    companion object {
        const val ACTION_START_BUILD = "dev.orangenative.action.START_BUILD"
        const val ACTION_CANCEL_BUILD = "dev.orangenative.action.CANCEL_BUILD"

        const val EXTRA_TITLE_ID = "title_id"
        const val EXTRA_GAME_NAME = "game_name"
        const val EXTRA_LAUNCH_PATH = "launch_path"
        const val EXTRA_AOT_CPU = "aot_cpu"
        const val EXTRA_AOT_SHADERS = "aot_shaders"

        private const val CHANNEL_ID = "orange_native_build"
        private const val NOTIFICATION_ID = 4201
    }

    private val worker = Executors.newSingleThreadExecutor()

    override fun onCreate() {
        super.onCreate()
        ensureChannel()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent == null) {
            stopSelf(startId)
            return START_NOT_STICKY
        }

        if (intent.action == ACTION_CANCEL_BUILD) {
            OrangeBuildManager.cancelBuild()
            return START_NOT_STICKY
        }

        val titleId = intent.getLongExtra(EXTRA_TITLE_ID, 0L)
        val gameName = intent.getStringExtra(EXTRA_GAME_NAME) ?: "Wii U Game"
        val launchPath = intent.getStringExtra(EXTRA_LAUNCH_PATH) ?: ""
        val enableCpu = intent.getBooleanExtra(EXTRA_AOT_CPU, true)
        val enableShaders = intent.getBooleanExtra(EXTRA_AOT_SHADERS, true)

        startForeground(NOTIFICATION_ID, buildNotification(gameName, "Preparing Orange Native Build...", 0))

        worker.execute {
            try {
                val nm = getSystemService(NotificationManager::class.java)
                val result = NativeOrangeAot.nativeBuildGame(
                    titleId = titleId,
                    launchPath = launchPath,
                    enableAotCpu = enableCpu,
                    enableAotShaders = enableShaders,
                    listener = NativeOrangeAot.BuildProgressListener { stage, totalStages, cur, tot, msg ->
                        OrangeBuildManager.onProgressUpdate(titleId, gameName, stage, totalStages, cur, tot, msg)
                        val pct = (OrangeBuildManager.buildState.value.overallProgress * 100f).toInt().coerceIn(0, 100)
                        nm?.notify(NOTIFICATION_ID, buildNotification(gameName, "[$stage/$totalStages] $msg", pct))
                    },
                )
                OrangeBuildManager.onBuildFinished(result, gameName)
            } catch (t: Throwable) {
                val failed = NativeOrangeAot.PackInfo(
                    titleId = titleId,
                    gameVersion = 0,
                    rpxSha256 = "",
                    aotCpuFunctions = 0,
                    aotCpuCodeBytes = 0L,
                    spirvShaders = 0,
                    vkPipelines = 0,
                    vkDriverCacheBytes = 0L,
                    gpuDriverName = "",
                    gpuPipelineUuid = "",
                    builtEpochSec = 0L,
                    status = "failed",
                    lastError = t.message ?: "Unexpected build error",
                )
                OrangeBuildManager.onBuildFinished(failed, gameName)
            } finally {
                stopForeground(STOP_FOREGROUND_REMOVE)
                stopSelf(startId)
            }
        }

        return START_NOT_STICKY
    }

    override fun onDestroy() {
        worker.shutdownNow()
        super.onDestroy()
    }

    private fun ensureChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NotificationManager::class.java) ?: return
            val channel = NotificationChannel(
                CHANNEL_ID,
                "Orange Native Builds",
                NotificationManager.IMPORTANCE_LOW,
            ).apply {
                description = "Shows progress while compiling Wii U games into Orange Native packs"
            }
            nm.createNotificationChannel(channel)
        }
    }

    private fun buildNotification(gameName: String, text: String, percent: Int): Notification {
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_orange_launcher_fg)
            .setContentTitle("Building $gameName")
            .setContentText(text)
            .setOnlyAlertOnce(true)
            .setOngoing(true)
            .setProgress(100, percent, percent <= 0)
            .build()
    }
}
