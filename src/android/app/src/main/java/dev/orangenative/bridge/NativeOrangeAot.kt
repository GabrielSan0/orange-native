package dev.orangenative.bridge

import androidx.annotation.Keep

/**
 * JNI bridge to Orange Native's C++ AOT engine (`src/OrangeAot/` + `NativeOrangeAot.cpp`).
 *
 * All native symbols live inside `libCemuAndroid.so` (already loaded by `NativeLib`).
 */
@Keep
object NativeOrangeAot {
    @Keep
    data class PackInfo(
        val titleId: Long,
        val gameVersion: Int,
        val rpxSha256: String,
        val aotCpuFunctions: Int,
        val aotCpuCodeBytes: Long,
        val spirvShaders: Int,
        val vkPipelines: Int,
        val vkDriverCacheBytes: Long,
        val gpuDriverName: String,
        val gpuPipelineUuid: String,
        val builtEpochSec: Long,
        val status: String,
        val lastError: String,
    ) {
        val isReady: Boolean get() = status == "ready"
        val isFailed: Boolean get() = status == "failed"
    }

    @Keep
    fun interface BuildProgressListener {
        fun onProgress(stage: Int, totalStages: Int, current: Int, total: Int, message: String)
    }

    @JvmStatic
    external fun nativeGetPackInfo(titleId: Long): PackInfo?

    @JvmStatic
    external fun nativeDeletePack(titleId: Long): Boolean

    @JvmStatic
    external fun nativeCancelBuild()

    @JvmStatic
    external fun nativeIsBuilding(): Boolean

    @JvmStatic
    external fun nativeBuildGame(
        titleId: Long,
        launchPath: String,
        enableAotCpu: Boolean,
        enableAotShaders: Boolean,
        listener: BuildProgressListener?,
    ): PackInfo
}
