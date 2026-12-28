#include "OrangeAotCpu.h"
#include "OrangePack.h"

#include "Cafe/HW/Espresso/PPCState.h"
#include "Cafe/HW/Espresso/Recompiler/PPCRecompiler.h"
#include "Cafe/HW/MMU/MMU.h"
#include "util/MemMapper/MemMapper.h"

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#if BOOST_OS_LINUX || BOOST_OS_MACOS || BOOST_PLAT_ANDROID
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

// Forward declarations from BackendAArch64.cpp / PPCRecompiler.cpp / PPCInterpreterFPU.cpp
#if defined(__aarch64__)
void* PPCRecompiler_virtualHLE(PPCInterpreter_t* ppcInterpreter, uint32 hleFuncId);
#elif defined(ARCH_X86_64)
void* ATTR_MS_ABI PPCRecompiler_virtualHLE(PPCInterpreter_t* hCPU, uint32 hleFuncId);
#endif
ATTR_MS_ABI uint32 PPCRecompiler_GetTBL();
ATTR_MS_ABI uint32 PPCRecompiler_GetTBU();
ATTR_MS_ABI double fres_espresso(double input);
ATTR_MS_ABI double frsqrte_espresso(double input);

bool PPCRecompiler_CompileAddressForOrangeAot(
	uint32 ppcAddress,
	uint32 sectionStart,
	uint32 sectionEnd,
	std::vector<OrangeAot::AotEntryPoint>& outEntries,
	const void*& outCodePtr,
	size_t& outCodeSize,
	size_t& outAllocSize,
	uint32& outPpcSize);
void PPCRecompiler_FreeAotTempCode(const void* codePtr, size_t allocSize);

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
		std::atomic<bool> s_recordingActive{false};
		uint64_t s_recordTitleId = 0;
		std::string s_recordRpxSha256;
		std::unordered_set<uint32_t> s_knownAddresses;
		std::vector<RecordedFunction> s_recordedFunctions;
		uint64_t s_recordedBytes = 0;

		constexpr uint64_t kMaxAotCodeBytes = 256ull * 1024ull * 1024ull;
		constexpr size_t kMaxRecordedFunctions = 80000;

		inline uint32_t ReadBigEndian32(const uint8_t* ptr)
		{
			return (static_cast<uint32_t>(ptr[0]) << 24) |
			       (static_cast<uint32_t>(ptr[1]) << 16) |
			       (static_cast<uint32_t>(ptr[2]) << 8) |
			       (static_cast<uint32_t>(ptr[3]);
		}

		inline size_t AlignUp(size_t value, size_t align)
		{
			return (value + align - 1) & ~(align - 1);
		}

		bool WriteAotCacheFile(
			uint64_t titleId,
			const std::string& rpxSha256,
			const std::vector<RecordedFunction>& functions,
			uint32_t& outTotalEntries,
			uint64_t& outTotalCodeBytes)
		{
			outTotalEntries = 0;
			outTotalCodeBytes = 0;

			uint64_t totalArenaBytes = 0;
			uint32_t totalEntries = 0;
			for (const auto& fn : functions)
			{
				if (fn.arm64Code.empty() || fn.entryPoints.empty())
					continue;
				totalArenaBytes = AlignUp(totalArenaBytes, 16) + fn.arm64Code.size();
				totalEntries += static_cast<uint32_t>(fn.entryPoints.size());
			}
			totalArenaBytes = AlignUp(totalArenaBytes, 16);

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
			header.functionCount = static_cast<uint32_t>(functions.size());
			header.totalEntryPoints = totalEntries;
			header.totalCodeBytes = totalArenaBytes;

			out.write(reinterpret_cast<const char*>(&header), sizeof(header));

			uint64_t arenaOffset = 0;
			for (const auto& fn : functions)
			{
				arenaOffset = AlignUp(arenaOffset, 16);
				AotFuncRecordHeader recHdr{};
				recHdr.ppcAddress = fn.ppcAddress;
				recHdr.ppcSize = fn.ppcSize;
				recHdr.codeOffsetInArena = static_cast<uint32_t>(arenaOffset);
				recHdr.codeSize = static_cast<uint32_t>(fn.arm64Code.size());
				recHdr.entryPointCount = static_cast<uint32_t>(fn.entryPoints.size());
				out.write(reinterpret_cast<const char*>(&recHdr), sizeof(recHdr));
				if (!fn.entryPoints.empty())
					out.write(reinterpret_cast<const char*>(fn.entryPoints.data()), fn.entryPoints.size() * sizeof(AotEntryPoint));
				arenaOffset += fn.arm64Code.size();
			}

			uint64_t writtenCode = 0;
			static const uint8_t kZeroPad[16]{};
			for (const auto& fn : functions)
			{
				const uint64_t aligned = AlignUp(writtenCode, 16);
				if (aligned > writtenCode)
				{
					out.write(reinterpret_cast<const char*>(kZeroPad), aligned - writtenCode);
					writtenCode = aligned;
				}
				if (!fn.arm64Code.empty())
				{
					out.write(reinterpret_cast<const char*>(fn.arm64Code.data()), fn.arm64Code.size());
					writtenCode += fn.arm64Code.size();
				}
			}
			if (header.totalCodeBytes > writtenCode)
				out.write(reinterpret_cast<const char*>(kZeroPad), header.totalCodeBytes - writtenCode);

			out.flush();
			const bool ok = out.good();
			out.close();
			if (!ok)
			{
				fs::remove(tmpPath, ec);
				return false;
			}

			fs::rename(tmpPath, cachePath, ec);
			if (ec)
			{
				fs::remove(cachePath, ec);
				ec.clear();
				fs::rename(tmpPath, cachePath, ec);
			}
			if (ec)
				return false;

			outTotalEntries = totalEntries;
			outTotalCodeBytes = header.totalCodeBytes;
			return true;
		}

		bool ReadAotCacheFile(
			uint64_t titleId,
			const std::string& expectedRpxSha256,
			std::vector<RecordedFunction>& outFunctions)
		{
			outFunctions.clear();
			const fs::path cachePath = GetAotCpuCachePath(titleId);
			std::error_code ec;
			if (!fs::exists(cachePath, ec))
				return false;

			std::ifstream in(cachePath, std::ios::binary);
			if (!in.is_open())
				return false;

			AotFileHeader header{};
			in.read(reinterpret_cast<char*>(&header), sizeof(header));
			if (!in.good() || header.magic != kOrangeCodeCacheMagic || header.abiVersion != kOrangeAotCpuAbiVersion || header.titleId != titleId)
				return false;

			if (!expectedRpxSha256.empty())
			{
				std::string fileHash(header.rpxSha256, strnlen(header.rpxSha256, 64));
				if (fileHash != expectedRpxSha256)
					return false;
			}

			if (header.functionCount == 0 || header.totalCodeBytes == 0 || header.totalCodeBytes > (512ull * 1024ull * 1024ull))
				return false;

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
					return false;
			}

			std::vector<uint8_t> codeBlob(static_cast<size_t>(header.totalCodeBytes));
			in.read(reinterpret_cast<char*>(codeBlob.data()), static_cast<std::streamsize>(header.totalCodeBytes));
			if (!in.good())
				return false;

			outFunctions.reserve(header.functionCount);
			for (auto& rec : records)
			{
				if (rec.hdr.codeSize == 0 || rec.hdr.codeOffsetInArena + rec.hdr.codeSize > header.totalCodeBytes)
					continue;
				RecordedFunction fn;
				fn.ppcAddress = rec.hdr.ppcAddress;
				fn.ppcSize = rec.hdr.ppcSize;
				fn.arm64Code.assign(
					codeBlob.begin() + rec.hdr.codeOffsetInArena,
					codeBlob.begin() + rec.hdr.codeOffsetInArena + rec.hdr.codeSize);
				fn.entryPoints = std::move(rec.entries);
				outFunctions.push_back(std::move(fn));
			}
			return !outFunctions.empty();
		}

#if defined(__aarch64__) && (BOOST_OS_LINUX || BOOST_PLAT_ANDROID)
		// Per-function SIGSEGV/SIGBUS recovery guard scoped strictly to the AOT worker thread.
		thread_local sigjmp_buf s_aotJmpBuf;
		thread_local volatile sig_atomic_t s_aotGuardActive = 0;
		std::atomic<bool> s_aotSignalHandlerInstalled{false};
		struct sigaction s_prevSigSegv{};
		struct sigaction s_prevSigBus{};

		void AotFaultSignalHandler(int sig, siginfo_t* info, void* ucontext)
		{
			if (s_aotGuardActive)
			{
				s_aotGuardActive = 0;
				siglongjmp(s_aotJmpBuf, sig);
			}
			// Not our AOT compile guard — chain to previous handler
			const struct sigaction& prev = (sig == SIGSEGV) ? s_prevSigSegv : s_prevSigBus;
			if (prev.sa_flags & SA_SIGINFO)
			{
				if (prev.sa_sigaction)
					prev.sa_sigaction(sig, info, ucontext);
			}
			else if (prev.sa_handler != SIG_DFL && prev.sa_handler != SIG_IGN)
			{
				prev.sa_handler(sig);
			}
			else
			{
				signal(sig, SIG_DFL);
				raise(sig);
			}
		}

		struct ScopedAotSignalGuard
		{
			ScopedAotSignalGuard()
			{
				struct sigaction sa{};
				sa.sa_sigaction = AotFaultSignalHandler;
				sigemptyset(&sa.sa_mask);
				sa.sa_flags = SA_SIGINFO | SA_NODEFER;
				sigaction(SIGSEGV, &sa, &s_prevSigSegv);
				sigaction(SIGBUS, &sa, &s_prevSigBus);
				s_aotSignalHandlerInstalled.store(true, std::memory_order_release);
			}

			~ScopedAotSignalGuard()
			{
				s_aotGuardActive = 0;
				sigaction(SIGSEGV, &s_prevSigSegv, nullptr);
				sigaction(SIGBUS, &s_prevSigBus, nullptr);
				s_aotSignalHandlerInstalled.store(false, std::memory_order_release);
			}
		};
#endif
	} // namespace

	void InitHostCallTable()
	{
		if (!ppcRecompilerInstanceData)
			return;
		std::lock_guard lock(s_hostCallMutex);
		ppcRecompilerInstanceData->orangeVirtualHLE = reinterpret_cast<void*>(&PPCRecompiler_virtualHLE);
		std::memset(ppcRecompilerInstanceData->orangeHostCallTable, 0, sizeof(ppcRecompilerInstanceData->orangeHostCallTable));
		// Deterministic fixed slots for all C++ host helpers emitted via IMLType::CALL_IMM.
		// Invariant indices guarantee orange_code.bin remains valid across restarts and ASLR.
		ppcRecompilerInstanceData->orangeHostCallTable[0] = reinterpret_cast<void*>(&PPCRecompiler_GetTBL);
		ppcRecompilerInstanceData->orangeHostCallTable[1] = reinterpret_cast<void*>(&PPCRecompiler_GetTBU);
		ppcRecompilerInstanceData->orangeHostCallTable[2] = reinterpret_cast<void*>(&fres_espresso);
		ppcRecompilerInstanceData->orangeHostCallTable[3] = reinterpret_cast<void*>(&frsqrte_espresso);
		s_hostCallCount = 4;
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

	void BeginRuntimeRecording(uint64_t titleId, const std::string& rpxSha256)
	{
#if defined(__aarch64__)
		if (titleId == 0 || rpxSha256.empty())
			return;
		std::lock_guard lock(s_recordMutex);
		s_recordTitleId = titleId;
		s_recordRpxSha256 = rpxSha256;
		s_recordedFunctions.clear();
		s_recordedBytes = 0;
		s_recordingActive.store(true, std::memory_order_release);
#endif
	}

	bool IsRuntimeRecordingActive()
	{
		return s_recordingActive.load(std::memory_order_acquire);
	}

	void RecordCompiledAArch64Function(
		uint32_t ppcAddress,
		uint32_t ppcSize,
		const void* codePtr,
		size_t codeSize,
		const std::vector<AotEntryPoint>& entryPoints)
	{
		if (!s_recordingActive.load(std::memory_order_acquire))
			return;
		if (!codePtr || codeSize == 0 || codeSize > (1024u * 1024u) || entryPoints.empty())
			return;

		std::lock_guard lock(s_recordMutex);
		if (!s_recordingActive.load(std::memory_order_relaxed))
			return;
		if (s_recordedFunctions.size() >= kMaxRecordedFunctions || s_recordedBytes + codeSize > kMaxAotCodeBytes)
			return;
		if (s_knownAddresses.find(ppcAddress) != s_knownAddresses.end())
			return;

		s_knownAddresses.insert(ppcAddress);
		RecordedFunction rec;
		rec.ppcAddress = ppcAddress;
		rec.ppcSize = ppcSize;
		rec.arm64Code.resize(codeSize);
		std::memcpy(rec.arm64Code.data(), codePtr, codeSize);
		rec.entryPoints = entryPoints;
		s_recordedBytes += codeSize;
		s_recordedFunctions.push_back(std::move(rec));
	}

	void FlushRuntimeRecording()
	{
#if defined(__aarch64__)
		std::vector<RecordedFunction> newFuncs;
		uint64_t titleId = 0;
		std::string rpxSha256;
		{
			std::lock_guard lock(s_recordMutex);
			s_recordingActive.store(false, std::memory_order_release);
			titleId = s_recordTitleId;
			rpxSha256 = s_recordRpxSha256;
			newFuncs.swap(s_recordedFunctions);
			s_knownAddresses.clear();
			s_recordedBytes = 0;
			s_recordTitleId = 0;
			s_recordRpxSha256.clear();
		}

		if (titleId == 0 || rpxSha256.empty() || newFuncs.empty())
			return;

		std::vector<RecordedFunction> merged;
		std::unordered_set<uint32_t> existingAddrs;
		if (ReadAotCacheFile(titleId, rpxSha256, merged))
		{
			existingAddrs.reserve(merged.size() + newFuncs.size());
			for (const auto& fn : merged)
				existingAddrs.insert(fn.ppcAddress);
		}

		uint32_t addedCount = 0;
		for (auto& fn : newFuncs)
		{
			if (existingAddrs.insert(fn.ppcAddress).second)
			{
				merged.push_back(std::move(fn));
				addedCount++;
			}
		}

		if (addedCount == 0)
			return;

		uint32_t totalEntries = 0;
		uint64_t totalCodeBytes = 0;
		if (WriteAotCacheFile(titleId, rpxSha256, merged, totalEntries, totalCodeBytes))
		{
			cemuLog_log(LogType::Force, "[OrangeAotCpu] Saved +{} runtime ARM64 functions (total {}, {:.1f} MB) for {:016x}",
			            addedCount, merged.size(), static_cast<double>(totalCodeBytes) / (1024.0 * 1024.0), titleId);

			auto pack = LoadPackInfo(titleId);
			if (pack.has_value())
			{
				pack->rpxSha256 = rpxSha256;
				pack->aotCpuFunctions = static_cast<uint32_t>(merged.size());
				pack->aotCpuCodeBytes = totalCodeBytes;
				if (pack->status == "unbuilt")
					pack->status = "ready";
				SavePackInfo(*pack);
			}
		}
#endif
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

	std::vector<std::pair<uint32_t, size_t>> DiscoverPowerPCFunctions(const std::vector<ExecSectionRange>& execSections)
	{
		std::vector<std::pair<uint32_t, size_t>> result;
		if (!memory_base || execSections.empty())
			return result;

		std::unordered_map<uint32_t, size_t> addrToSection;
		size_t totalBytes = 0;
		for (const auto& sec : execSections)
			totalBytes += sec.size;
		addrToSection.reserve(totalBytes / 64 + 64);

		auto findSectionForAddr = [&](uint32_t addr) -> size_t {
			for (size_t idx = 0; idx < execSections.size(); ++idx)
			{
				const uint32_t s = execSections[idx].start;
				const uint32_t e = s + execSections[idx].size;
				if (addr >= s && addr + 4 <= e)
					return idx;
			}
			return SIZE_MAX;
		};

		for (size_t secIdx = 0; secIdx < execSections.size(); ++secIdx)
		{
			const uint32_t secStart = execSections[secIdx].start;
			const uint32_t secEnd = secStart + execSections[secIdx].size;
			if (execSections[secIdx].size < 8 || !memory_isAddressRangeAccessible(secStart, execSections[secIdx].size))
				continue;

			for (uint32_t addr = secStart; addr + 4 <= secEnd; addr += 4)
			{
				const uint32_t inst = ReadBigEndian32(memory_base + addr);

				// 1. Direct PowerPC `bl` (opcode 18, LK=1, AA=0): strong call-target indicator
				if ((inst & 0xFC000003u) == 0x48000001u)
				{
					int32_t disp = static_cast<int32_t>(inst & 0x03FFFFFCu);
					if (disp & 0x02000000)
						disp |= static_cast<int32_t>(0xFC000000u);
					const uint32_t target = static_cast<uint32_t>(static_cast<int64_t>(addr) + disp);
					if ((target & 3u) == 0)
					{
						const size_t targetSec = findSectionForAddr(target);
						if (targetSec != SIZE_MAX)
							addrToSection.try_emplace(target, targetSec);
					}
				}

				// 2. Classic Wii U GHS prologue: `mflr r0` (0x7C0802A6) + `stwu r1, -N(r1)` (0x9421xxxx)
				if (addr + 8 <= secEnd)
				{
					const uint32_t next = ReadBigEndian32(memory_base + addr + 4);
					const bool isMflrStwu = (inst == 0x7C0802A6u) && ((next & 0xFFFF0000u) == 0x94210000u);
					const bool isStwuMflr = ((inst & 0xFFFF0000u) == 0x94210000u) && (next == 0x7C0802A6u);
					if (isMflrStwu || isStwuMflr)
						addrToSection.try_emplace(addr, secIdx);
				}
			}
		}

		result.reserve(addrToSection.size());
		for (const auto& kv : addrToSection)
			result.emplace_back(kv.first, kv.second);
		std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		return result;
	}

	bool BuildAotCpuCacheFromLoadedMemory(
		uint64_t titleId,
		const std::vector<ExecSectionRange>& execSections,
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
		if (!ppcRecompilerInstanceData || execSections.empty())
		{
			cemuLog_log(LogType::Force, "[OrangeAotCpu] Recompiler not initialized or no executable sections");
			return false;
		}

		const auto candidates = DiscoverPowerPCFunctions(execSections);
		outStats.candidateFunctions = static_cast<uint32_t>(candidates.size());

		if (progressCb)
			progressCb(0, outStats.candidateFunctions, fmt::format("Encontradas {} funciones PowerPC", outStats.candidateFunctions));

		if (candidates.empty())
			return false;

		// Run the heavy IML + AArch64 compilation loop on a dedicated 8MB-stack pthread
		// with per-function SIGSEGV/SIGBUS fault isolation, while marshaling progress
		// callbacks back to this (JNI) thread so JNIEnv* is never touched cross-thread.
		struct WorkerContext
		{
			const std::vector<ExecSectionRange>* execSections = nullptr;
			const std::vector<std::pair<uint32_t, size_t>>* candidates = nullptr;
			const std::atomic<bool>* cancelFlag = nullptr;
			std::vector<RecordedFunction> compiled;
			uint32_t skippedFaults = 0;
			uint64_t totalArenaBytes = 0;
			bool cancelled = false;

			std::mutex progressMutex;
			std::condition_variable progressCv;
			bool progressDirty = false;
			bool done = false;
			uint32_t progressCur = 0;
			uint32_t progressCompiled = 0;
			uint64_t progressBytes = 0;
		};

		WorkerContext ctx;
		ctx.execSections = &execSections;
		ctx.candidates = &candidates;
		ctx.cancelFlag = &cancelFlag;
		ctx.compiled.reserve(candidates.size());

		auto workerEntry = [](void* arg) -> void* {
			auto* c = static_cast<WorkerContext*>(arg);
#if BOOST_OS_LINUX || BOOST_PLAT_ANDROID
			ScopedAotSignalGuard signalGuard;
#endif
			const auto& secs = *c->execSections;
			const auto& cands = *c->candidates;

			for (size_t i = 0; i < cands.size(); ++i)
			{
				if (c->cancelFlag->load(std::memory_order_relaxed))
				{
					c->cancelled = true;
					break;
				}
				if (c->totalArenaBytes >= kMaxAotCodeBytes)
					break;

				const uint32_t ppcAddr = cands[i].first;
				const auto& sec = secs[cands[i].second];
				const uint32_t secStart = sec.start;
				const uint32_t secEnd = sec.start + sec.size;

				std::vector<AotEntryPoint> entries;
				const void* codePtr = nullptr;
				size_t codeSize = 0;
				size_t allocSize = 0;
				uint32_t ppcSize = 0;
				bool compiledOk = false;

#if BOOST_OS_LINUX || BOOST_PLAT_ANDROID
				s_aotGuardActive = 1;
				if (sigsetjmp(s_aotJmpBuf, 1) == 0)
				{
					compiledOk = PPCRecompiler_CompileAddressForOrangeAot(
						ppcAddr, secStart, secEnd, entries, codePtr, codeSize, allocSize, ppcSize);
				}
				else
				{
					compiledOk = false;
					codePtr = nullptr;
					codeSize = 0;
					allocSize = 0;
					c->skippedFaults++;
				}
				s_aotGuardActive = 0;
#else
				compiledOk = PPCRecompiler_CompileAddressForOrangeAot(
					ppcAddr, secStart, secEnd, entries, codePtr, codeSize, allocSize, ppcSize);
#endif

				if (compiledOk && codePtr && codeSize > 0 && !entries.empty())
				{
					RecordedFunction rec;
					rec.ppcAddress = ppcAddr;
					rec.ppcSize = ppcSize;
					rec.arm64Code.resize(codeSize);
					std::memcpy(rec.arm64Code.data(), codePtr, codeSize);
					rec.entryPoints = std::move(entries);

					c->totalArenaBytes = AlignUp(c->totalArenaBytes, 16) + rec.arm64Code.size();
					c->compiled.push_back(std::move(rec));
				}

				if (codePtr && allocSize > 0)
					PPCRecompiler_FreeAotTempCode(codePtr, allocSize);

				if ((i & 0x3Fu) == 0 || i + 1 == cands.size())
				{
					std::lock_guard lock(c->progressMutex);
					c->progressCur = static_cast<uint32_t>(i + 1);
					c->progressCompiled = static_cast<uint32_t>(c->compiled.size());
					c->progressBytes = c->totalArenaBytes;
					c->progressDirty = true;
					c->progressCv.notify_one();
				}
			}

			{
				std::lock_guard lock(c->progressMutex);
				c->done = true;
				c->progressCv.notify_one();
			}
			return nullptr;
		};

#if BOOST_OS_LINUX || BOOST_PLAT_ANDROID
		pthread_t workerThread{};
		pthread_attr_t attr;
		pthread_attr_init(&attr);
		pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
		const int rc = pthread_create(&workerThread, &attr, workerEntry, &ctx);
		pthread_attr_destroy(&attr);
		if (rc != 0)
		{
			cemuLog_log(LogType::Force, "[OrangeAotCpu] Failed to spawn 8MB AOT compiler thread (rc={})", rc);
			return false;
		}

		// Pump progress notifications on the calling (JNI) thread until worker finishes
		while (true)
		{
			uint32_t cur = 0;
			uint32_t comp = 0;
			uint64_t bytes = 0;
			bool hasProgress = false;
			bool isDone = false;
			{
				std::unique_lock lock(ctx.progressMutex);
				ctx.progressCv.wait(lock, [&] { return ctx.progressDirty || ctx.done; });
				if (ctx.progressDirty)
				{
					cur = ctx.progressCur;
					comp = ctx.progressCompiled;
					bytes = ctx.progressBytes;
					ctx.progressDirty = false;
					hasProgress = true;
				}
				isDone = ctx.done;
			}
			if (hasProgress && progressCb)
			{
				progressCb(
					cur,
					outStats.candidateFunctions,
					fmt::format("AOT ARM64: {}/{} funciones ({:.1f} MB)", comp, outStats.candidateFunctions, static_cast<double>(bytes) / (1024.0 * 1024.0)));
			}
			if (isDone)
				break;
		}

		pthread_join(workerThread, nullptr);
#else
		workerEntry(&ctx);
#endif

		if (ctx.cancelled || cancelFlag.load(std::memory_order_relaxed))
			return false;

		if (ctx.compiled.empty())
		{
			cemuLog_log(LogType::Force, "[OrangeAotCpu] No PowerPC functions could be compiled (skippedFaults={})", ctx.skippedFaults);
			return false;
		}

		uint32_t totalEntries = 0;
		uint64_t totalCodeBytes = 0;
		if (!WriteAotCacheFile(titleId, rpxSha256, ctx.compiled, totalEntries, totalCodeBytes))
			return false;

		outStats.compiledFunctions = static_cast<uint32_t>(ctx.compiled.size());
		outStats.skippedFaults = ctx.skippedFaults;
		outStats.totalEntryPoints = totalEntries;
		outStats.totalCodeBytes = totalCodeBytes;
		cemuLog_log(LogType::Force, "[OrangeAotCpu] Built AOT ARM64 cache: {} functions ({} skipped), {:.1f} MB for {:016x}",
		            outStats.compiledFunctions, outStats.skippedFaults, static_cast<double>(totalCodeBytes) / (1024.0 * 1024.0), titleId);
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
		{
			std::lock_guard lock(s_recordMutex);
			s_knownAddresses.clear();
			s_knownAddresses.reserve(records.size());
			for (const auto& rec : records)
			{
				if (rec.hdr.codeOffsetInArena + rec.hdr.codeSize > header.totalCodeBytes)
					continue;
				s_knownAddresses.insert(rec.hdr.ppcAddress);
				for (const auto& ep : rec.entries)
				{
					if (ep.ppcAddr >= PPC_REC_CODE_AREA_END || (ep.ppcAddr & 3u) != 0)
						continue;
					if (ep.codeOffset >= rec.hdr.codeSize)
						continue;
					PPCRecompiler_allocateRange(ep.ppcAddr, 4);
					void* entryPtr = baseBytes + rec.hdr.codeOffsetInArena + ep.codeOffset;
					ppcRecompilerInstanceData->ppcRecompilerDirectJumpTable[ep.ppcAddr / 4] = reinterpret_cast<PPCREC_JUMP_ENTRY>(entryPtr);
					restoredEntries++;
				}
			}
		}

		cemuLog_log(LogType::Force, "[OrangeAotCpu] Restored {} AOT ARM64 functions ({} entrypoints, {:.1f} MB) for {:016x}",
		            header.functionCount, restoredEntries, static_cast<double>(header.totalCodeBytes) / (1024.0 * 1024.0), titleId);
		return header.functionCount;
#endif
	}
} // namespace OrangeAot
