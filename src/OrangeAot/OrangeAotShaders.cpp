#include "OrangeAotShaders.h"

#include "Cafe/HW/Latte/Core/LatteShaderCache.h"
#include "Cafe/HW/Latte/Renderer/Renderer.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/RendererShaderVk.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanPipelineStableCache.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/VulkanRenderer.h"
#include "Cemu/FileCache/FileCache.h"
#include "config/ActiveSettings.h"

#include <chrono>
#include <thread>

// Forward declarations from LatteShaderCache.cpp
bool LatteShaderCache_readSeparableShader(uint8* shaderInfoData, sint32 shaderInfoSize);
void LatteShaderCache_initCompileQueue();
void LatteShaderCache_updateCompileQueue(sint32 maxRemainingEntries);

namespace OrangeAot
{
	bool BuildAotShadersAndPipelines(
		uint64_t titleId,
		AotShaderBuildStats& outStats,
		const ShaderProgressCallback& progressCb,
		const std::atomic<bool>& cancelFlag)
	{
		outStats = {};

#ifndef ENABLE_VULKAN
		return false;
#else
		auto* vkr = VulkanRenderer::GetInstance();
		if (!vkr)
		{
			cemuLog_log(LogType::Force, "[OrangeAotShaders] VulkanRenderer is not initialized");
			return false;
		}

		vkr->GetDriverIdentity(outStats.gpuDriverName, outStats.gpuPipelineUuid);

		// Stage 1: Load transferable shader cache -> decompile Latte R700 -> precompile SPIR-V
		const fs::path shaderCachePath = ActiveSettings::GetCachePath("shaderCache/transferable/{:016x}_shaders.bin", titleId);
		std::error_code ec;
		if (fs::exists(shaderCachePath, ec))
		{
			RendererShaderVk::ShaderCacheLoading_begin(titleId);
			LatteShaderCache_initCompileQueue();

			FileCache* shaderCache = FileCache::Open(shaderCachePath, false, LatteShaderCache_getShaderCacheExtraVersion(titleId));
			if (shaderCache)
			{
				const uint32_t totalShaders = shaderCache->GetFileCount();
				const uint32_t maxIndex = shaderCache->GetMaximumFileIndex();
				outStats.transferableShaders = totalShaders;

				if (progressCb)
					progressCb(1, 0, totalShaders, fmt::format("Precompiling {} Latte shaders to SPIR-V...", totalShaders));

				uint32_t loaded = 0;
				for (uint32_t idx = 0; idx <= maxIndex; ++idx)
				{
					if (cancelFlag.load(std::memory_order_relaxed))
					{
						LatteShaderCache_updateCompileQueue(0);
						delete shaderCache;
						RendererShaderVk::ShaderCacheLoading_end();
						RendererShaderVk::ShaderCacheLoading_Close();
						return false;
					}

					uint64 nameA = 0, nameB = 0;
					std::vector<uint8> blob;
					if (shaderCache->GetFileByIndex(idx, &nameA, &nameB, blob))
					{
						if (LatteShaderCache_readSeparableShader(blob.data(), static_cast<sint32>(blob.size())))
						{
							loaded++;
							LatteShaderCache_updateCompileQueue(16);
							if (progressCb && ((loaded & 0xFu) == 0 || loaded == totalShaders))
							{
								progressCb(1, loaded, totalShaders, fmt::format("SPIR-V shaders: {}/{}", loaded, totalShaders));
							}
						}
					}
				}

				LatteShaderCache_updateCompileQueue(0);
				outStats.spirvCompiled = loaded;
				delete shaderCache;
			}

			RendererShaderVk::ShaderCacheLoading_end();
			RendererShaderVk::ShaderCacheLoading_Close();
			cemuLog_log(LogType::Force, "[OrangeAotShaders] Precompiled {} SPIR-V shaders for {:016x}", outStats.spirvCompiled, titleId);
		}
		else
		{
			if (progressCb)
				progressCb(1, 1, 1, "No transferable shader cache yet (runtime SPIR-V learning enabled)");
		}

		if (cancelFlag.load(std::memory_order_relaxed))
			return false;

		// Stage 2: Prewarm Vulkan PSOs via VulkanPipelineStableCache
		const fs::path pipelineCachePath = ActiveSettings::GetCachePath("shaderCache/transferable/{:016x}_vkpipeline.bin", titleId);
		if (fs::exists(pipelineCachePath, ec))
		{
			auto& stableCache = VulkanPipelineStableCache::GetInstance();
			const uint32_t totalPipelines = stableCache.BeginLoading(titleId);
			outStats.pipelinesTotal = totalPipelines;

			if (progressCb)
				progressCb(2, 0, totalPipelines, fmt::format("Prewarming {} Vulkan pipelines ({})...", totalPipelines, outStats.gpuDriverName));

			uint32_t loadedPipelines = 0;
			uint32_t missingShaders = 0;
			uint32_t lastReported = UINT32_MAX;
			while (stableCache.UpdateLoading(loadedPipelines, missingShaders))
			{
				if (cancelFlag.load(std::memory_order_relaxed))
				{
					stableCache.EndLoading();
					stableCache.Close();
					return false;
				}
				if (progressCb && loadedPipelines != lastReported)
				{
					lastReported = loadedPipelines;
					progressCb(2, loadedPipelines, totalPipelines, fmt::format("Vulkan PSOs: {}/{}", loadedPipelines, totalPipelines));
				}
			}

			outStats.pipelinesCompiled = loadedPipelines;
			stableCache.EndLoading();
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			stableCache.Close();
			cemuLog_log(LogType::Force, "[OrangeAotShaders] Prewarmed {} Vulkan PSOs for {:016x}", outStats.pipelinesCompiled, titleId);
		}
		else
		{
			if (progressCb)
				progressCb(2, 1, 1, fmt::format("Driver ready ({}) — PSO cache initialized", outStats.gpuDriverName));
		}

		// Stage 3: Synchronously flush VkPipelineCache to disk for zero-stutter launch
		outStats.driverCacheBytes = vkr->FlushPipelineCacheSync(titleId);
		if (progressCb)
		{
			progressCb(3, 1, 1, fmt::format("Saved Vulkan driver cache ({:.1f} KB)", static_cast<double>(outStats.driverCacheBytes) / 1024.0));
		}

		return true;
#endif
	}
} // namespace OrangeAot
