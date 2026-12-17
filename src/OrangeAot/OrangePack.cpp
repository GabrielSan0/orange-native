#include "OrangePack.h"

#include "config/ActiveSettings.h"

#include <chrono>
#include <fstream>
#include <openssl/sha.h>
#include <sstream>

namespace OrangeAot
{
	fs::path GetPackDir(uint64_t titleId)
	{
		return ActiveSettings::GetCachePath("orange_packs/{:016x}", titleId);
	}

	fs::path GetPackManifestPath(uint64_t titleId)
	{
		return GetPackDir(titleId) / "orange-pack.tsv";
	}

	fs::path GetAotCpuCachePath(uint64_t titleId)
	{
		return GetPackDir(titleId) / "orange_code.bin";
	}

	std::string Sha256Hex(const uint8_t* data, size_t size)
	{
		unsigned char hash[SHA256_DIGEST_LENGTH]{};
		SHA256(data, size, hash);
		static constexpr char kHex[] = "0123456789abcdef";
		std::string out;
		out.reserve(SHA256_DIGEST_LENGTH * 2);
		for (unsigned char b : hash)
		{
			out.push_back(kHex[(b >> 4) & 0xF]);
			out.push_back(kHex[b & 0xF]);
		}
		return out;
	}

	static std::string SanitizeTsvValue(std::string value)
	{
		for (char& c : value)
		{
			if (c == '\t' || c == '\r' || c == '\n')
				c = ' ';
		}
		return value;
	}

	std::optional<OrangePackInfo> LoadPackInfo(uint64_t titleId)
	{
		const fs::path manifestPath = GetPackManifestPath(titleId);
		std::error_code ec;
		if (!fs::exists(manifestPath, ec))
			return std::nullopt;

		std::ifstream in(manifestPath, std::ios::in);
		if (!in.is_open())
			return std::nullopt;

		OrangePackInfo info{};
		info.titleId = titleId;

		std::string line;
		while (std::getline(in, line))
		{
			if (line.empty() || line[0] == '#')
				continue;
			const size_t tab = line.find('\t');
			if (tab == std::string::npos)
				continue;
			const std::string key = line.substr(0, tab);
			const std::string val = line.substr(tab + 1);

			try
			{
				if (key == "format_version")
					info.formatVersion = static_cast<uint32_t>(std::stoul(val));
				else if (key == "aot_cpu_abi")
					info.aotCpuAbi = static_cast<uint32_t>(std::stoul(val));
				else if (key == "game_version")
					info.gameVersion = static_cast<uint32_t>(std::stoul(val));
				else if (key == "rpx_sha256")
					info.rpxSha256 = val;
				else if (key == "aot_cpu_functions")
					info.aotCpuFunctions = static_cast<uint32_t>(std::stoul(val));
				else if (key == "aot_cpu_code_bytes")
					info.aotCpuCodeBytes = std::stoull(val);
				else if (key == "spirv_shaders")
					info.spirvShaders = static_cast<uint32_t>(std::stoul(val));
				else if (key == "vk_pipelines")
					info.vkPipelines = static_cast<uint32_t>(std::stoul(val));
				else if (key == "vk_driver_cache_bytes")
					info.vkDriverCacheBytes = std::stoull(val);
				else if (key == "gpu_driver_name")
					info.gpuDriverName = val;
				else if (key == "gpu_pipeline_uuid")
					info.gpuPipelineUuid = val;
				else if (key == "built_epoch")
					info.builtEpochSec = std::stoull(val);
				else if (key == "status")
					info.status = val;
				else if (key == "last_error")
					info.lastError = val;
			}
			catch (...)
			{
				// Ignore malformed optional fields
			}
		}

		return info;
	}

	bool SavePackInfo(const OrangePackInfo& info)
	{
		const fs::path packDir = GetPackDir(info.titleId);
		std::error_code ec;
		fs::create_directories(packDir, ec);
		if (ec)
			return false;

		const fs::path tmpPath = packDir / "orange-pack.tsv.tmp";
		const fs::path dstPath = GetPackManifestPath(info.titleId);

		{
			std::ofstream out(tmpPath, std::ios::out | std::ios::trunc);
			if (!out.is_open())
				return false;

			out << "# Orange Native Pack Manifest\n";
			out << "title_id\t" << fmt::format("{:016x}", info.titleId) << "\n";
			out << "format_version\t" << info.formatVersion << "\n";
			out << "aot_cpu_abi\t" << info.aotCpuAbi << "\n";
			out << "game_version\t" << info.gameVersion << "\n";
			out << "rpx_sha256\t" << SanitizeTsvValue(info.rpxSha256) << "\n";
			out << "aot_cpu_functions\t" << info.aotCpuFunctions << "\n";
			out << "aot_cpu_code_bytes\t" << info.aotCpuCodeBytes << "\n";
			out << "spirv_shaders\t" << info.spirvShaders << "\n";
			out << "vk_pipelines\t" << info.vkPipelines << "\n";
			out << "vk_driver_cache_bytes\t" << info.vkDriverCacheBytes << "\n";
			out << "gpu_driver_name\t" << SanitizeTsvValue(info.gpuDriverName) << "\n";
			out << "gpu_pipeline_uuid\t" << SanitizeTsvValue(info.gpuPipelineUuid) << "\n";
			out << "built_epoch\t" << info.builtEpochSec << "\n";
			out << "status\t" << SanitizeTsvValue(info.status) << "\n";
			if (!info.lastError.empty())
				out << "last_error\t" << SanitizeTsvValue(info.lastError) << "\n";
			out.flush();
			if (!out.good())
				return false;
		}

		fs::rename(tmpPath, dstPath, ec);
		if (ec)
		{
			fs::remove(dstPath, ec);
			ec.clear();
			fs::rename(tmpPath, dstPath, ec);
		}
		return !ec;
	}

	bool DeletePack(uint64_t titleId)
	{
		std::error_code ec;
		fs::remove_all(GetPackDir(titleId), ec);
		return !ec;
	}
} // namespace OrangeAot
