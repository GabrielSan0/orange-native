#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace OrangeAot
{
	struct AotShaderBuildStats
	{
		uint32_t transferableShaders = 0;
		uint32_t spirvCompiled = 0;
		uint32_t pipelinesTotal = 0;
		uint32_t pipelinesCompiled = 0;
		uint64_t driverCacheBytes = 0;
		std::string gpuDriverName;
		std::string gpuPipelineUuid;
	};

	using ShaderProgressCallback = std::function<void(uint32_t phase, uint32_t current, uint32_t total, const std::string& detail)>;

	// Runs headless AOT shader + Vulkan PSO prewarming for `titleId` using the active VulkanRenderer.
	// Populates `shaderCache/precompiled/<titleId>_spirv.bin` and flushes `shaderCache/driver/vk/<titleId>.bin`.
	bool BuildAotShadersAndPipelines(
		uint64_t titleId,
		AotShaderBuildStats& outStats,
		const ShaderProgressCallback& progressCb,
		const std::atomic<bool>& cancelFlag);
} // namespace OrangeAot
