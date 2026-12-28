package dev.orangenative.pack

import android.content.Context
import android.content.Intent
import androidx.core.content.ContextCompat
import dev.orangenative.bridge.NativeOrangeAot
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

/**
 * Central state holder for Orange Native's Peanuts-style Build -> Progress -> Play pipeline.
 */
object OrangeBuildManager {
    data class ActiveBuildState(
        val titleId: Long = 0L,
        val gameName: String = "",
        val isRunning: Boolean = false,
        val stage: Int = 0,
        val totalStages: Int = 4,
        val current: Int = 0,
        val total: Int = 1,
        val overallProgress: Float = 0f,
        val statusMessage: String = "",
        val errorMessage: String? = null,
    )

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    private val _buildState = MutableStateFlow(ActiveBuildState())
    val buildState: StateFlow<ActiveBuildState> = _buildState.asStateFlow()

    private val _packMap = MutableStateFlow<Map<Long, NativeOrangeAot.PackInfo>>(emptyMap())
    val packMap: StateFlow<Map<Long, NativeOrangeAot.PackInfo>> = _packMap.asStateFlow()

    fun refreshPackInfo(titleId: Long) {
        scope.launch {
            val info = runCatching { NativeOrangeAot.nativeGetPackInfo(titleId) }.getOrNull()
            _packMap.update { current ->
                if (info != null) current + (titleId to info) else current - titleId
            }
        }
    }

    fun refreshAll(titleIds: List<Long>) {
        scope.launch {
            val loaded = buildMap {
                for (id in titleIds) {
                    val info = runCatching { NativeOrangeAot.nativeGetPackInfo(id) }.getOrNull()
                    if (info != null) put(id, info)
                }
            }
            _packMap.value = loaded
        }
    }

    fun startBuild(
        @Suppress("UNUSED_PARAMETER") context: Context,
        titleId: Long,
        gameName: String,
        launchPath: String,
        enableAotCpu: Boolean = true,
        enableAotShaders: Boolean = true,
    ) {
        if (_buildState.value.isRunning) return

        _buildState.value = ActiveBuildState(
            titleId = titleId,
            gameName = gameName,
            isRunning = true,
            stage = 1,
            totalStages = 4,
            current = 0,
            total = 1,
            overallProgress = 0.02f,
            statusMessage = "Iniciando Orange Native Build...",
        )

        // Run directly on background IO coroutine to avoid Android 13/14 ForegroundService restrictions
        scope.launch {
            try {
                val result = NativeOrangeAot.nativeBuildGame(
                    titleId = titleId,
                    launchPath = launchPath,
                    enableAotCpu = enableAotCpu,
                    enableAotShaders = enableAotShaders,
                    listener = NativeOrangeAot.BuildProgressListener { stage, totalStages, cur, tot, msg ->
                        onProgressUpdate(titleId, gameName, stage, totalStages, cur, tot, msg)
                    },
                )
                if (result.isReady) {
                    _buildState.update {
                        it.copy(
                            stage = it.totalStages,
                            current = 1,
                            total = 1,
                            overallProgress = 1f,
                            statusMessage = "¡Orange Pack listo para jugar!",
                        )
                    }
                    delay(550)
                }
                onBuildFinished(result, gameName)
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
                    lastError = t.message ?: "Error inesperado durante el Build",
                )
                onBuildFinished(failed, gameName)
            }
        }
    }

    fun cancelBuild() {
        runCatching { NativeOrangeAot.nativeCancelBuild() }
        _buildState.update { it.copy(statusMessage = "Cancelando build...") }
    }

    fun deletePack(titleId: Long) {
        scope.launch {
            runCatching { NativeOrangeAot.nativeDeletePack(titleId) }
            _packMap.update { it - titleId }
        }
    }

    internal fun onProgressUpdate(
        titleId: Long,
        gameName: String,
        stage: Int,
        totalStages: Int,
        current: Int,
        total: Int,
        message: String,
    ) {
        val safeStages = totalStages.coerceAtLeast(1)
        val stageFrac = if (total > 0) (current.toFloat() / total.toFloat()).coerceIn(0f, 1f) else 0f
        // Realistic weighted progress so heavy stages (CPU AOT & Vulkan PSOs) fill the bar smoothly to 100%
        val overall = when (safeStages) {
            3 -> when (stage) {
                1 -> 0.02f + stageFrac * 0.06f          // 2% -> 8% (Mount & validate)
                2 -> 0.08f + stageFrac * 0.87f          // 8% -> 95% (AOT PowerPC -> ARM64)
                else -> 0.95f + stageFrac * 0.05f       // 95% -> 100% (Finalize pack)
            }
            4 -> when (stage) {
                1 -> 0.02f + stageFrac * 0.05f          // 2% -> 7% (Mount & validate)
                2 -> 0.07f + stageFrac * 0.53f          // 7% -> 60% (AOT PowerPC -> ARM64)
                3 -> 0.60f + stageFrac * 0.36f          // 60% -> 96% (Vulkan SPIR-V & PSOs)
                else -> 0.96f + stageFrac * 0.04f       // 96% -> 100% (Finalize pack)
            }
            else -> (((stage - 1).coerceAtLeast(0) + stageFrac) / safeStages.toFloat())
        }.coerceIn(0.02f, 1f)

        _buildState.value = ActiveBuildState(
            titleId = titleId,
            gameName = gameName,
            isRunning = true,
            stage = stage,
            totalStages = safeStages,
            current = current,
            total = total,
            overallProgress = overall,
            statusMessage = message,
        )
    }

    internal fun onBuildFinished(result: NativeOrangeAot.PackInfo, gameName: String) {
        _packMap.update { it + (result.titleId to result) }
        _buildState.value = ActiveBuildState(
            titleId = result.titleId,
            gameName = gameName,
            isRunning = false,
            stage = if (result.isReady) 4 else 0,
            totalStages = 4,
            current = 1,
            total = 1,
            overallProgress = if (result.isReady) 1f else 0f,
            statusMessage = if (result.isReady) "¡Orange Pack listo para jugar!" else (result.lastError.ifBlank { "Build detenido" }),
            errorMessage = if (result.isFailed) result.lastError else null,
        )
    }
}
