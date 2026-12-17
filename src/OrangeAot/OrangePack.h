#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace OrangeAot
{
	inline constexpr uint32_t kOrangePackFormatVersion = 1;
	inline constexpr uint32_t kOrangeAotCpuAbiVersion = 1;

	struct OrangePackInfo
	{
		uint64_t titleId = 0;
		uint32_t formatVersion = kOrangePackFormatVersion;
		uint32_t aotCpuAbi = kOrangeAotCpuAbiVersion;
		uint32_t gameVersion = 0;
		std::string rpxSha256;
		uint32_t aotCpuFunctions = 0;
		uint64_t aotCpuCodeBytes = 0;
		uint32_t spirvShaders = 0;
		uint32_t vkPipelines = 0;
		uint64_t vkDriverCacheBytes = 0;
		std::string gpuDriverName;
		std::string gpuPipelineUuid;
		uint64_t builtEpochSec = 0;
		std::string status = "unbuilt"; // "unbuilt" | "building" | "ready" | "stale_driver" | "failed"
		std::string lastError;
	};

	// Returns `<cachePath>/orange_packs/<titleId:016x>`
	fs::path GetPackDir(uint64_t titleId);
	fs::path GetPackManifestPath(uint64_t titleId);
	fs::path GetAotCpuCachePath(uint64_t titleId);

	std::optional<OrangePackInfo> LoadPackInfo(uint64_t titleId);
	bool SavePackInfo(const OrangePackInfo& info);
	bool DeletePack(uint64_t titleId);

	// Computes lowercase SHA-256 hex digest of a memory buffer
	std::string Sha256Hex(const uint8_t* data, size_t size);
} // namespace OrangeAot
