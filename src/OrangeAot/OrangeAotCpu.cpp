#include "OrangeAotCpu.h"
#include "OrangePack.h"

#include "Cafe/HW/Espresso/PPCState.h"
#include "Cafe/HW/Espresso/Recompiler/PPCRecompiler.h"
#include "Cafe/HW/MMU/MMU.h"
#include "util/MemMapper/MemMapper.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unordered_set>

#if BOOST_OS_LINUX || BOOST_OS_MACOS || BOOST_PLAT_ANDROID
#include <sys/mman.h>
#include <unistd.h>
#endif

// Forward declarations from BackendAArch64.cpp / PPCRecompiler.cpp
#if defined(__aarch64__)
void* PPCRecompiler_virtualHLE(PPCInterpreter_t* ppcInterpreter, uint32 hleFuncId);
#elif defined(ARCH_X86_64)
void* ATTR_MS_ABI PPCRecompiler_virtualHLE(PPCInterpreter_t* hCPU, uint32 hleFuncId);
#endif
bool PPCRecompiler_CompileAddressForOrangeAot(uint32 ppcAddress, std::vector<OrangeAot::AotEntryPoint>& outEntries, const void*& outCodePtr, size_t& outCodeSize, uint32& outPpcSize);
void PPCRecompiler_FreeAotTempCode(const void* codePtr, size_t codeSize);

namespace OrangeAot
{
	namespace
	{
		struct RecordedFunction
		{
			uint32_t ppcAddress = 0;
			uint32_t ppcSize = 0;
			std::vector<uint8_t> arm64Code;
			std::vector<AotEntryPoint> entryPoints;
		};

		struct AotFileHeader
		{
			uint32_t magic;
			uint32_t abiVersion;
			uint64_t titleId;
			char rpxSha256[64];
			uint32_t functionCount;
			uint32_t totalEntryPoints;
			uint64_t totalCodeBytes;
		};

		struct AotFuncRecordHeader
		{
			uint32_t ppcAddress;
			uint32_t ppcSize;
			uint32_t codeOffsetInArena;
			uint32_t codeSize;
			uint32_t entryPointCount;
			uint32_t reserved;
		};

		std::mutex s_hostCallMutex;
		uint32_t s_hostCallCount = 0;

		std::mutex s_arenaMutex;
		void* s_loadedArenaBase = nullptr;
		size_t s_loadedArenaSize = 0;

		std::mutex s_recordMutex;
		bool s_recordingActive = false;
		std::vector<RecordedFunction> s_recordedFunctions;

		inline uint32_t ReadBigEndian32(const uint8_t* ptr)
		{
			return (static_cast<uint32_t>(ptr[0]) << 24) |
			       (static_cast<uint32_t>(ptr[1]) << 16) |
			       (static_cast<uint32_t>(ptr[2]) << 8) |
			       static_cast<uint32_t>(ptr[3]);
		}

		inline size_t AlignUp(size_t value, size_t align)
		{
			return (value + align - 1) & ~(align - 1);
		}
	} // namespace

	void InitHostCallTable()
	{
		if (!ppcRecompilerInstanceData)
			return;
		std::lock_guard lock(s_hostCallMutex);
		ppcRecompilerInstanceData->orangeVirtualHLE = reinterpret_cast<void*>(&PPCRecompiler_virtualHLE);
		std::memset(ppcRecompilerInstanceData->orangeHostCallTable, 0, sizeof(ppcRecompilerInstanceData->orangeHostCallTable));
		s_hostCallCount = 0;
	}

	uint32_t RegisterHostCall(uint64_t hostAddress)
	{
		if (!ppcRecompilerInstanceData || hostAddress == 0)
			return UINT32_MAX;

		std::lock_guard lock(s_hostCallMutex);
		void* target = reinterpret_cast<void*>(static_cast<uintptr_t>(hostAddress));
		for (uint32_t i = 0; i < s_hostCallCount; ++i)
		{
			if (ppcRecompilerInstanceData->orangeHostCallTable[i] == target)
				return i;
		}
		if (s_hostCallCount >= kOrangeMaxHostCalls)
			return UINT32_MAX;

		const uint32_t idx = s_hostCallCount++;
		ppcRecompilerInstanceData->orangeHostCallTable[idx] = target;
		return idx;
	}

	void RecordCompiledAArch64Function(
		uint32_t ppcAddress,
		uint32_t ppcSize,
		const void* codePtr,
		size_t codeSize,
		const std::vector<AotEntryPoint>& entryPoints)
	{
		std::lock_guard lock(s_recordMutex);
		if (!s_recordingActive || !codePtr || codeSize == 0 || entryPoints.empty())
			return;

		RecordedFunction rec;
		rec.ppcAddress = ppcAddress;
		rec.ppcSize = ppcSize;
		rec.arm64Code.resize(codeSize);
		std::memcpy(rec.arm64Code.data(), codePtr, codeSize);
		rec.entryPoints = entryPoints;
		s_recordedFunctions.push_back(std::move(rec));
	}

	void ReleaseLoadedAotArena()
	{
		std::lock_guard lock(s_arenaMutex);
		if (s_loadedArenaBase && s_loadedArenaSize > 0)
		{
#if BOOST_OS_LINUX || BOOST_OS_MACOS || BOOST_PLAT_ANDROID
			munmap(s_loadedArenaBase, s_loadedArenaSize);
#else
			MemMapper::FreeMemory(s_loadedArenaBase, s_loadedArenaSize, true);
#endif
			s_loadedArenaBase = nullptr;
			s_loadedArenaSize = 0;
		}
	}

	std::vector<uint32_t> DiscoverPowerPCFunctions(uint32_t textStart, uint32_t textSize)
	{
		std::vector<uint32_t> result;
		if (!memory_base || textSize < 8)
			return result;

		const uint32_t textEnd = textStart + textSize;
		std::unordered_set<uint32_t> uniqueAddrs;
		uniqueAddrs.reserve(textSize / 64);

		for (uint32_t addr = textStart; addr + 4 <= textEnd; addr += 4)
		{
			const uint32_t inst = ReadBigEndian32(memory_base + addr);

			// 1. Direct PowerPC `bl` (opcode 18, LK=1, AA=0): strong call-target indicator
			if ((inst & 0xFC000003u) == 0x48000001u)
			{
				int32_t disp = static_cast<int32_t>(inst & 0x03FFFFFCu);
				if (disp & 0x02000000)
					disp |= static_cast<int32_t>(0xFC000000u);
				const uint32_t target = static_cast<uint32_t>(static_cast<int64_t>(addr) + disp);
				if (target >= textStart && target < textEnd && (target & 3u) == 0)
					uniqueAddrs.insert(target);
			}

			// 2. Classic Wii U GHS prologue: `mflr r0` (0x7C0802A6) followed by `stwu r1, -N(r1)` (0x9421xxxx)
			//    or reversed order `stwu r1, -N(r1)` followed by `mflr r0`.
			if (addr + 8 <= textEnd)
			{
				const uint32_t next = ReadBigEndian32(memory_base + addr + 4);
				const bool isMflrStwu = (inst == 0x7C0802A6u) && ((next & 0xFFFF0000u) == 0x94210000u);
				const bool isStwuMflr = ((inst & 0xFFFF0000u) == 0x94210000u) && (next == 0x7C0802A6u);
				if (isMflrStwu || isStwuMflr)
					uniqueAddrs.insert(addr);
			}
		}

		result.assign(uniqueAddrs.begin(), uniqueAddrs.end());
		std::sort(result.begin(), result.end());
		return result;
	}

	bool BuildAotCpuCacheFromLoadedMemory(
		uint64_t titleId,
		uint32_t textStart,
		uint32_t textSize,
		const std::string& rpxSha256,
		AotCpuBuildStats& outStats,
		const CpuProgressCallback& progressCb,
		const std::atomic<bool>& cancelFlag)
	{
		outStats = {};
		outStats.rpxSha256 = rpxSha256;

#if !defined(__aarch64__)
		cemuLog_log(LogType::Force, "[OrangeAotCpu] AOT ARM64 compilation skipped on non-AArch64 host");
		return true;
#else
		if (!ppcRecompilerInstanceData)
		{
			cemuLog_log(LogType::Force, "[OrangeAotCpu] Recompiler not initialized");
			return false;
		}

		const auto candidates = DiscoverPowerPCFunctions(textStart, textSize);
		outStats.candidateFunctions = static_cast<uint32_t>(candidates.size());

		if (progressCb)
			progressCb(0, outStats.candidateFunctions, fmt::format("Found {} PowerPC functions", outStats.candidateFunctions));

		std::vector<RecordedFunction> compiled;
		compiled.reserve(candidates.size());
		uint64_t totalArenaBytes = 0;
		uint32_t totalEntries = 0;

		for (size_t i = 0; i < candidates.size(); ++i)
		{
			if (cancelFlag.load(std::memory_order_relaxed))
				return false;

			const uint32_t ppcAddr = candidates[i];
			std::vector<AotEntryPoint> entries;
			const void* codePtr = nullptr;
			size_t codeSize = 0;
			uint32_t ppcSize = 0;

			if (PPCRecompiler_CompileAddressForOrangeAot(ppcAddr, entries, codePtr, codeSize, ppcSize) &&
			    codePtr && codeSize > 0 && !entries.empty())
			{
				RecordedFunction rec;
				rec.ppcAddress = ppcAddr;
				rec.ppcSize = ppcSize;
				rec.arm64Code.resize(codeSize);
				std::memcpy(rec.arm64Code.data(), codePtr, codeSize);
				rec.entryPoints = std::move(entries);

				totalArenaBytes = AlignUp(totalArenaBytes, 16) + rec.arm64Code.size();
				totalEntries += static_cast<uint32_t>(rec.entryPoints.size());
				compiled.push_back(std::move(rec));
			}
			// Free temporary per-function mmap immediately to avoid hitting Android vm.max_map_count
			PPCRecompiler_FreeAotTempCode(codePtr, codeSize);

			if (progressCb && ((i & 0x3Fu) == 0 || i + 1 == candidates.size()))
			{
				progressCb(
					static_cast<uint32_t>(i + 1),
					outStats.candidateFunctions,
					fmt::format("AOT ARM64: {}/{} functions ({:.1f} MB)", compiled.size(), outStats.candidateFunctions, static_cast<double>(totalArenaBytes) / (1024.0 * 1024.0)));
			}
		}

		// Serialize into `<cachePath>/orange_packs/<titleId>/orange_code.bin`
		const fs::path packDir = GetPackDir(titleId);
		std::error_code ec;
		fs::create_directories(packDir, ec);
		const fs::path cachePath = GetAotCpuCachePath(titleId);
		const fs::path tmpPath = cachePath.string() + ".tmp";

		std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
		if (!out.is_open())
			return false;

		AotFileHeader header{};
		header.magic = kOrangeCodeCacheMagic;
		header.abiVersion = kOrangeAotCpuAbiVersion;
		header.titleId = titleId;
		std::memcpy(header.rpxSha256, rpxSha256.data(), std::min<size_t>(64, rpxSha256.size()));
		header.functionCount = static_cast<uint32_t>(compiled.size());
		header.totalEntryPoints = totalEntries;
		header.totalCodeBytes = AlignUp(totalArenaBytes, 16);

		out.write(reinterpret_cast<const char*>(&header), sizeof(header));

		uint64_t arenaOffset = 0;
		for (const auto& fn : compiled)
		{
			arenaOffset = AlignUp(arenaOffset, 16);
			AotFuncRecordHeader recHdr{};
			recHdr.ppcAddress = fn.ppcAddress;
			recHdr.ppcSize = fn.ppcSize;
			recHdr.codeOffsetInArena = static_cast<uint32_t>(arenaOffset);
			recHdr.codeSize = static_cast<uint32_t>(fn.arm64Code.size());
			recHdr.entryPointCount = static_cast<uint32_t>(fn.entryPoints.size());
			out.write(reinterpret_cast<const char*>(&recHdr), sizeof(recHdr));
			out.write(reinterpret_cast<const char*>(fn.entryPoints.data()), fn.entryPoints.size() * sizeof(AotEntryPoint));
			arenaOffset += fn.arm64Code.size();
		}

		// Write contiguous ARM64 code blob
		uint64_t writtenCode = 0;
		static const uint8_t kZeroPad[16]{};
		for (const auto& fn : compiled)
		{
			const uint64_t aligned = AlignUp(writtenCode, 16);
			if (aligned > writtenCode)
			{
				out.write(reinterpret_cast<const char*>(kZeroPad), aligned - writtenCode);
				writtenCode = aligned;
			}
			out.write(reinterpret_cast<const char*>(fn.arm64Code.data()), fn.arm64Code.size());
			writtenCode += fn.arm64Code.size();
		}
		if (header.totalCodeBytes > writtenCode)
			out.write(reinterpret_cast<const char*>(kZeroPad), header.totalCodeBytes - writtenCode);

		out.flush();
		const bool ok = out.good();
		out.close();
		if (!ok)
			return false;

		fs::rename(tmpPath, cachePath, ec);
		if (ec)
		{
			fs::remove(cachePath, ec);
			ec.clear();
			fs::rename(tmpPath, cachePath, ec);
		}
		if (ec)
			return false;

		outStats.compiledFunctions = static_cast<uint32_t>(compiled.size());
		outStats.totalEntryPoints = totalEntries;
		outStats.totalCodeBytes = header.totalCodeBytes;
		return true;
#endif
	}

	uint32_t TryLoadAotCpuCache(uint64_t titleId, const std::string& expectedRpxSha256)
	{
#if !defined(__aarch64__)
		return 0;
#else
		if (!ppcRecompilerInstanceData)
			return 0;

		const fs::path cachePath = GetAotCpuCachePath(titleId);
		std::error_code ec;
		if (!fs::exists(cachePath, ec))
			return 0;

		std::ifstream in(cachePath, std::ios::binary);
		if (!in.is_open())
			return 0;

		AotFileHeader header{};
		in.read(reinterpret_cast<char*>(&header), sizeof(header));
		if (!in.good() || header.magic != kOrangeCodeCacheMagic || header.abiVersion != kOrangeAotCpuAbiVersion || header.titleId != titleId)
			return 0;

		if (!expectedRpxSha256.empty())
		{
			std::string fileHash(header.rpxSha256, strnlen(header.rpxSha256, 64));
			if (fileHash != expectedRpxSha256)
			{
				cemuLog_log(LogType::Force, "[OrangeAotCpu] RPX hash mismatch for {:016x}, rebuilding on demand", titleId);
				return 0;
			}
		}

		if (header.functionCount == 0 || header.totalCodeBytes == 0 || header.totalCodeBytes > (512ull * 1024ull * 1024ull))
			return 0;

		struct LoadedRecord
		{
			AotFuncRecordHeader hdr;
			std::vector<AotEntryPoint> entries;
		};
		std::vector<LoadedRecord> records(header.functionCount);
		for (uint32_t i = 0; i < header.functionCount; ++i)
		{
			in.read(reinterpret_cast<char*>(&records[i].hdr), sizeof(AotFuncRecordHeader));
			records[i].entries.resize(records[i].hdr.entryPointCount);
			if (records[i].hdr.entryPointCount > 0)
				in.read(reinterpret_cast<char*>(records[i].entries.data()), records[i].entries.size() * sizeof(AotEntryPoint));
			if (!in.good())
				return 0;
		}

		// Map contiguous RW arena -> read code -> mprotect RX + clear icache
		ReleaseLoadedAotArena();
		const size_t pageSize = static_cast<size_t>(sysconf(_SC_PAGESIZE));
		const size_t arenaSize = AlignUp(static_cast<size_t>(header.totalCodeBytes), pageSize);
		void* arena = mmap(nullptr, arenaSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (arena == MAP_FAILED)
			return 0;

		in.read(static_cast<char*>(arena), static_cast<std::streamsize>(header.totalCodeBytes));
		if (!in.good())
		{
			munmap(arena, arenaSize);
			return 0;
		}

		if (mprotect(arena, arenaSize, PROT_READ | PROT_EXEC) != 0)
		{
			munmap(arena, arenaSize);
			return 0;
		}
		__builtin___clear_cache(static_cast<char*>(arena), static_cast<char*>(arena) + header.totalCodeBytes);

		{
			std::lock_guard lock(s_arenaMutex);
			s_loadedArenaBase = arena;
			s_loadedArenaSize = arenaSize;
		}

		uint32_t restoredEntries = 0;
		auto* baseBytes = static_cast<uint8_t*>(arena);
		for (const auto& rec : records)
		{
			if (rec.hdr.codeOffsetInArena + rec.hdr.codeSize > header.totalCodeBytes)
				continue;
			for (const auto& ep : rec.entries)
			{
				if (ep.ppcAddr >= PPC_REC_CODE_AREA_END || (ep.ppcAddr & 3u) != 0)
					continue;
				if (ep.codeOffset >= rec.hdr.codeSize)
					continue;
				void* entryPtr = baseBytes + rec.hdr.codeOffsetInArena + ep.codeOffset;
				ppcRecompilerInstanceData->ppcRecompilerDirectJumpTable[ep.ppcAddr / 4] = reinterpret_cast<PPCREC_JUMP_ENTRY>(entryPtr);
				restoredEntries++;
			}
		}

		cemuLog_log(LogType::Force, "[OrangeAotCpu] Restored {} AOT ARM64 functions ({} entrypoints, {:.1f} MB) for {:016x}",
		            header.functionCount, restoredEntries, static_cast<double>(header.totalCodeBytes) / (1024.0 * 1024.0), titleId);
		return header.functionCount;
#endif
	}
} // namespace OrangeAot
