#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace OrangeAot
{
	inline constexpr size_t kOrangeMaxHostCalls = 128;
	inline constexpr uint32_t kOrangeCodeCacheMagic = 0x31434E4Fu; // "ONC1"

	struct ExecSectionRange
	{
		uint32_t start = 0;
		uint32_t size = 0;
	};

	struct AotEntryPoint
	{
		uint32_t ppcAddr;
		uint32_t codeOffset;
	};

	struct AotCpuBuildStats
	{
		uint32_t candidateFunctions = 0;
		uint32_t compiledFunctions = 0;
		uint32_t skippedFaults = 0;
		uint32_t totalEntryPoints = 0;
		uint64_t totalCodeBytes = 0;
		std::string rpxSha256;
	};

	using CpuProgressCallback = std::function<void(uint32_t current, uint32_t total, const std::string& detail)>;

	// Initializes the deterministic PIC host-call table inside PPCRecompilerInstanceData_t
	// (addressed via x27 = PPC_REC_INSTANCE_REG in BackendAArch64).
	void InitHostCallTable();

	// Registers a C++ host helper function pointer into the deterministic PIC table
	// and returns its index (or UINT32_MAX if the table is full).
	uint32_t RegisterHostCall(uint64_t hostAddress);

	// Starts/stops hybrid runtime recording of live-compiled ARM64 functions so that
	// functions missed by static RPX scanning are merged into orange_code.bin on exit.
	void BeginRuntimeRecording(uint64_t titleId, const std::string& rpxSha256);
	bool IsRuntimeRecordingActive();
	void FlushRuntimeRecording();

	// Called when a function is compiled at runtime; records its position-independent
	// ARM64 code + entrypoints when runtime recording is active.
	void RecordCompiledAArch64Function(
		uint32_t ppcAddress,
		uint32_t ppcSize,
		const void* codePtr,
		size_t codeSize,
		const std::vector<AotEntryPoint>& entryPoints);

	// Loads a prebuilt orange_code.bin for the active title into a contiguous RX arena
	// and populates ppcRecompilerDirectJumpTable before gameplay begins.
	// Returns the number of restored functions (0 if cache absent or mismatched).
	uint32_t TryLoadAotCpuCache(uint64_t titleId, const std::string& expectedRpxSha256);

	// Frees the contiguous RX arena when shutting down a title.
	void ReleaseLoadedAotArena();

	// Scans mapped executable PowerPC sections for function entrypoints
	// (standard Wii U GHS/PowerPC prologues: `mflr r0` + `stwu r1, -N(r1)` and direct `bl` targets).
	std::vector<std::pair<uint32_t, size_t>> DiscoverPowerPCFunctions(const std::vector<ExecSectionRange>& execSections);

	// Runs a hardened AOT CPU compilation pass over the loaded RPX executable sections
	// on an 8MB-stack worker thread with per-function fault isolation, and writes
	// `<cachePath>/orange_packs/<titleId>/orange_code.bin`.
	bool BuildAotCpuCacheFromLoadedMemory(
		uint64_t titleId,
		const std::vector<ExecSectionRange>& execSections,
		const std::string& rpxSha256,
		AotCpuBuildStats& outStats,
		const CpuProgressCallback& progressCb,
		const std::atomic<bool>& cancelFlag);
} // namespace OrangeAot
