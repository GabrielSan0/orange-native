#include "JNIUtils.h"
#include "Cafe/CafeSystem.h"
#include "Cafe/HW/Espresso/Recompiler/PPCRecompiler.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanAPI.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanRenderer.h"
#include "Cafe/TitleList/TitleInfo.h"
#include "Cafe/TitleList/TitleList.h"
#include "OrangeAot/OrangeAotCpu.h"
#include "OrangeAot/OrangeAotShaders.h"
#include "OrangeAot/OrangePack.h"
#include "WindowSystem.h"
#include "config/ActiveSettings.h"

#include <android/native_window_jni.h>
#include <atomic>
#include <chrono>
#include <stdexcept>

namespace
{
	std::atomic<bool> s_buildCancelFlag{false};
	std::atomic<bool> s_buildActive{false};

	struct HeadlessBuildSurface
	{
		HeadlessBuildSurface()
		{
			JNIEnv* env = JNIUtils::GetEnv();
			jclass stClass = env->FindClass("android/graphics/SurfaceTexture");
			jmethodID stCtor = env->GetMethodID(stClass, "<init>", "(I)V");
			jobject localSt = env->NewObject(stClass, stCtor, 0);

			jclass surfClass = env->FindClass("android/view/Surface");
			jmethodID surfCtor = env->GetMethodID(surfClass, "<init>", "(Landroid/graphics/SurfaceTexture;)V");
			jobject localSurf = env->NewObject(surfClass, surfCtor, localSt);

			m_surfaceTexture = env->NewGlobalRef(localSt);
			m_surface = env->NewGlobalRef(localSurf);
			m_window = ANativeWindow_fromSurface(env, m_surface);
			if (m_window)
				ANativeWindow_acquire(m_window);

			env->DeleteLocalRef(localSt);
			env->DeleteLocalRef(localSurf);
			env->DeleteLocalRef(stClass);
			env->DeleteLocalRef(surfClass);
		}

		~HeadlessBuildSurface()
		{
			JNIEnv* env = JNIUtils::GetEnv();
			if (m_window)
				ANativeWindow_release(m_window);
			if (m_surface)
			{
				jclass surfClass = env->FindClass("android/view/Surface");
				jmethodID releaseMid = env->GetMethodID(surfClass, "release", "()V");
				env->CallVoidMethod(m_surface, releaseMid);
				env->DeleteGlobalRef(m_surface);
				env->DeleteLocalRef(surfClass);
			}
			if (m_surfaceTexture)
			{
				jclass stClass = env->FindClass("android/graphics/SurfaceTexture");
				jmethodID releaseMid = env->GetMethodID(stClass, "release", "()V");
				env->CallVoidMethod(m_surfaceTexture, releaseMid);
				env->DeleteGlobalRef(m_surfaceTexture);
				env->DeleteLocalRef(stClass);
			}
		}

		ANativeWindow* window() const { return m_window; }

	  private:
		ANativeWindow* m_window = nullptr;
		jobject m_surface = nullptr;
		jobject m_surfaceTexture = nullptr;
	};

	void EmitProgress(JNIEnv* env, jobject listener, jmethodID onProgressMid, int stage, int totalStages, int current, int total, const std::string& message)
	{
		if (!listener || !onProgressMid)
			return;
		jstring jMsg = JNIUtils::ToJString(env, message);
		env->CallVoidMethod(listener, onProgressMid, static_cast<jint>(stage), static_cast<jint>(totalStages), static_cast<jint>(current), static_cast<jint>(total), jMsg);
		env->DeleteLocalRef(jMsg);
	}

	jobject PackInfoToJava(JNIEnv* env, const OrangeAot::OrangePackInfo& info)
	{
		jclass cls = env->FindClass("dev/orangenative/bridge/NativeOrangeAot$PackInfo");
		jmethodID ctor = env->GetMethodID(cls, "<init>", "(JILjava/lang/String;IJIIJLjava/lang/String;Ljava/lang/String;JLjava/lang/String;Ljava/lang/String;)V");
		jstring jRpxHash = JNIUtils::ToJString(env, info.rpxSha256);
		jstring jDriverName = JNIUtils::ToJString(env, info.gpuDriverName);
		jstring jDriverUuid = JNIUtils::ToJString(env, info.gpuPipelineUuid);
		jstring jStatus = JNIUtils::ToJString(env, info.status);
		jstring jLastErr = JNIUtils::ToJString(env, info.lastError);

		jobject obj = env->NewObject(
			cls,
			ctor,
			static_cast<jlong>(info.titleId),
			static_cast<jint>(info.gameVersion),
			jRpxHash,
			static_cast<jint>(info.aotCpuFunctions),
			static_cast<jlong>(info.aotCpuCodeBytes),
			static_cast<jint>(info.spirvShaders),
			static_cast<jint>(info.vkPipelines),
			static_cast<jlong>(info.vkDriverCacheBytes),
			jDriverName,
			jDriverUuid,
			static_cast<jlong>(info.builtEpochSec),
			jStatus,
			jLastErr);

		env->DeleteLocalRef(jRpxHash);
		env->DeleteLocalRef(jDriverName);
		env->DeleteLocalRef(jDriverUuid);
		env->DeleteLocalRef(jStatus);
		env->DeleteLocalRef(jLastErr);
		env->DeleteLocalRef(cls);
		return obj;
	}
} // namespace

extern "C" [[maybe_unused]] JNIEXPORT jobject JNICALL
Java_dev_orangenative_bridge_NativeOrangeAot_nativeGetPackInfo(JNIEnv* env, [[maybe_unused]] jclass clazz, jlong titleId)
{
	auto info = OrangeAot::LoadPackInfo(static_cast<uint64_t>(titleId));
	if (!info.has_value())
		return nullptr;
	return PackInfoToJava(env, *info);
}

extern "C" [[maybe_unused]] JNIEXPORT jboolean JNICALL
Java_dev_orangenative_bridge_NativeOrangeAot_nativeDeletePack([[maybe_unused]] JNIEnv* env, [[maybe_unused]] jclass clazz, jlong titleId)
{
	return OrangeAot::DeletePack(static_cast<uint64_t>(titleId)) ? JNI_TRUE : JNI_FALSE;
}

extern "C" [[maybe_unused]] JNIEXPORT void JNICALL
Java_dev_orangenative_bridge_NativeOrangeAot_nativeCancelBuild([[maybe_unused]] JNIEnv* env, [[maybe_unused]] jclass clazz)
{
	s_buildCancelFlag.store(true, std::memory_order_relaxed);
}

extern "C" [[maybe_unused]] JNIEXPORT jboolean JNICALL
Java_dev_orangenative_bridge_NativeOrangeAot_nativeIsBuilding([[maybe_unused]] JNIEnv* env, [[maybe_unused]] jclass clazz)
{
	return s_buildActive.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

extern "C" [[maybe_unused]] JNIEXPORT jobject JNICALL
Java_dev_orangenative_bridge_NativeOrangeAot_nativeBuildGame(
	JNIEnv* env,
	[[maybe_unused]] jclass clazz,
	jlong jTitleId,
	jstring jLaunchPath,
	jboolean enableAotCpu,
	jboolean enableAotShaders,
	jobject listener)
{
	const uint64_t titleId = static_cast<uint64_t>(jTitleId);
	const std::string launchPath = JNIUtils::FromJString(env, jLaunchPath);

	jclass listenerCls = listener ? env->GetObjectClass(listener) : nullptr;
	jmethodID onProgressMid = listenerCls ? env->GetMethodID(listenerCls, "onProgress", "(IIIILjava/lang/String;)V") : nullptr;

	OrangeAot::OrangePackInfo pack{};
	pack.titleId = titleId;
	pack.status = "building";
	pack.builtEpochSec = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(
		std::chrono::system_clock::now().time_since_epoch()).count());

	bool expected = false;
	if (!s_buildActive.compare_exchange_strong(expected, true))
	{
		pack.status = "failed";
		pack.lastError = "Another build is already running";
		if (listenerCls) env->DeleteLocalRef(listenerCls);
		return PackInfoToJava(env, pack);
	}

	s_buildCancelFlag.store(false, std::memory_order_relaxed);
	OrangeAot::SavePackInfo(pack);

	std::error_code preEc;
	const fs::path trShadersCheck = ActiveSettings::GetCachePath("shaderCache/transferable/{:016x}_shaders.bin", titleId);
	const fs::path trPipelinesCheck = ActiveSettings::GetCachePath("shaderCache/transferable/{:016x}_vkpipeline.bin", titleId);
	const bool willPrewarmVulkan = enableAotShaders && (fs::exists(trShadersCheck, preEc) || fs::exists(trPipelinesCheck, preEc));
	const int kTotalStages = willPrewarmVulkan ? 4 : 3;
	bool success = true;
	bool titlePrepared = false;

	try
	{
		// Stage 1: Validate & mount title (same flow as NativeEmulation_prepareTitle)
		EmitProgress(env, listener, onProgressMid, 1, kTotalStages, 0, 1, "Validando archivos del juego Wii U...");
		const fs::path launchFsPath = _utf8ToPath(launchPath);
		TitleInfo titleInfo(launchFsPath);
		if (!titleInfo.IsValid() || titleInfo.GetFormat() == TitleInfo::TitleDataFormat::INVALID_STRUCTURE)
		{
			throw std::runtime_error("Estructura de juego Wii U inválida o falta keys.txt");
		}

		CafeTitleList::AddTitleFromPath(launchFsPath);
		TitleId baseTitleId = titleInfo.GetAppTitleId();
		CafeTitleList::FindBaseTitleId(titleInfo.GetAppTitleId(), baseTitleId);

		auto prepStatus = CafeSystem::PrepareForegroundTitle(baseTitleId);
		if (prepStatus != CafeSystem::PREPARE_STATUS_CODE::SUCCESS)
		{
			throw std::runtime_error("No se pudo montar el título (verifica el archivo .wua o carpeta)");
		}
		titlePrepared = true;
		pack.gameVersion = CafeSystem::GetForegroundTitleVersion();
		EmitProgress(env, listener, onProgressMid, 1, kTotalStages, 1, 1, fmt::format("Título verificado (v{})", pack.gameVersion));

		// Stage 2: AOT PowerPC -> PIC ARM64 compilation
		if (enableAotCpu && !s_buildCancelFlag.load())
		{
			EmitProgress(env, listener, onProgressMid, 2, kTotalStages, 0, 1, "Enlazando RPX y aplicando parches...");
			std::vector<std::pair<uint32, uint32>> rawSections;
			std::string rpxSha256;
			if (!CafeSystem::OrangePrepareLinkedRpxForAot(rawSections, rpxSha256))
			{
				throw std::runtime_error("No se pudo enlazar el ejecutable RPX para compilación AOT");
			}
			std::vector<OrangeAot::ExecSectionRange> execSections;
			execSections.reserve(rawSections.size());
			for (const auto& sec : rawSections)
			{
				PPCRecompiler_allocateRange(sec.first, sec.second);
				execSections.push_back({sec.first, sec.second});
			}
			pack.rpxSha256 = rpxSha256;

			OrangeAot::AotCpuBuildStats cpuStats{};
			const bool cpuOk = OrangeAot::BuildAotCpuCacheFromLoadedMemory(
				titleId,
				execSections,
				rpxSha256,
				cpuStats,
				[&](uint32_t cur, uint32_t tot, const std::string& msg) {
					EmitProgress(env, listener, onProgressMid, 2, kTotalStages, static_cast<int>(cur), static_cast<int>(tot), msg);
				},
				s_buildCancelFlag);

			if (!cpuOk)
			{
				success = false;
				pack.lastError = s_buildCancelFlag.load() ? "Build cancelado" : "Falló la compilación AOT ARM64";
			}
			else
			{
				pack.aotCpuFunctions = cpuStats.compiledFunctions;
				pack.aotCpuCodeBytes = cpuStats.totalCodeBytes;
			}
		}

		// Stage 3: Headless Vulkan SPIR-V & PSO prewarm (only if transferable caches exist)
		if (success && enableAotShaders && !s_buildCancelFlag.load())
		{
			if (!willPrewarmVulkan)
			{
				EmitProgress(env, listener, onProgressMid, kTotalStages, kTotalStages, 0, 1, "Caché SPIR-V listo (se llenará automáticamente al jugar)");
			}
			else
			{
				EmitProgress(env, listener, onProgressMid, 3, kTotalStages, 0, 1, "Inicializando driver Vulkan headless...");
				InitializeGlobalVulkan();
				HeadlessBuildSurface headlessSurface;
				WindowSystem::GetWindowInfo().window_main.surface = headlessSurface.window();

				bool createdRenderer = false;
				if (!g_renderer)
				{
					g_renderer = std::make_unique<VulkanRenderer>();
					VulkanRenderer::GetInstance()->InitializeHeadlessForAot();
					createdRenderer = true;
				}

				OrangeAot::AotShaderBuildStats shaderStats{};
				const bool shaderOk = OrangeAot::BuildAotShadersAndPipelines(
					titleId,
					shaderStats,
					[&](uint32_t /*phase*/, uint32_t cur, uint32_t tot, const std::string& msg) {
						EmitProgress(env, listener, onProgressMid, 3, kTotalStages, static_cast<int>(cur), static_cast<int>(tot), msg);
					},
					s_buildCancelFlag);

				if (createdRenderer)
				{
					if (auto* vkr = VulkanRenderer::GetInstance())
						vkr->ShutdownHeadlessForAot();
					g_renderer.reset();
					WindowSystem::GetWindowInfo().window_main.surface = nullptr;
				}

				if (!shaderOk)
				{
					success = false;
					pack.lastError = s_buildCancelFlag.load() ? "Build cancelado" : "Falló el precalentamiento Vulkan";
				}
				else
				{
					pack.spirvShaders = shaderStats.spirvCompiled;
					pack.vkPipelines = shaderStats.pipelinesCompiled;
					pack.vkDriverCacheBytes = shaderStats.driverCacheBytes;
					pack.gpuDriverName = shaderStats.gpuDriverName;
					pack.gpuPipelineUuid = shaderStats.gpuPipelineUuid;
				}
			}
		}

		// Final stage: Finalize Orange Pack manifest
		if (success && !s_buildCancelFlag.load())
		{
			EmitProgress(env, listener, onProgressMid, kTotalStages, kTotalStages, 0, 1, "Guardando manifiesto orange-pack.tsv...");
			pack.status = "ready";
			pack.lastError.clear();
			OrangeAot::SavePackInfo(pack);
			EmitProgress(env, listener, onProgressMid, kTotalStages, kTotalStages, 1, 1, "¡Orange Pack listo para jugar!");
		}
		else
		{
			pack.status = s_buildCancelFlag.load() ? "unbuilt" : "failed";
			OrangeAot::SavePackInfo(pack);
		}
	}
	catch (const std::exception& ex)
	{
		pack.status = "failed";
		pack.lastError = ex.what();
		OrangeAot::SavePackInfo(pack);
	}

	if (titlePrepared)
		CafeSystem::OrangeShutdownAfterAot();

	s_buildActive.store(false, std::memory_order_relaxed);
	if (listenerCls)
		env->DeleteLocalRef(listenerCls);
	return PackInfoToJava(env, pack);
}
