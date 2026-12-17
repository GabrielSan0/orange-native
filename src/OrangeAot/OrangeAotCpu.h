#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct PPCRecFunction_t;
struct PPCRecompilerInstanceData_t;

namespace OrangeAot
{
	inline constexpr size_t kOrangeMaxHostCalls = 128;
	inline constexpr uint32_t kOrangeCodeCacheMagic = 0x31434E4Fu; // "ONC1"

	struct AotEntryPoint
	{
		uint32_t ppcAddr;
		uint32_t codeOffset;
	};

	struct AotCpuBuildStats
	{
		uint32_t candidateFunctions = 0;
		uint32_t compiledFunctions = 0;
		uint32_t totalEntryPoints = 0;
		uint64_t totalCodeBytes = 0;
		std::string rpxSha256;
	};

	using CpuProgressCallback = std::function<void(uint32_t current, uint32_t total, const std::string& detail)>;

	// Initializes the PIC host-call table inside PPCRecompilerInstanceData_t
	// (addressed via x27 = PPC_REC_INSTANCE_REG in BackendAArch64).
	void InitHostCallTable();

	// Registers a C++ host helper function pointer into the deterministic PIC table
	// and returns its index (or UINT32_MAX if the table is full).
	uint32_t RegisterHostCall(uint64_t hostAddress);

	// Called by BackendAArch64 when a function is compiled; optionally records its
	// position-independent ARM64 code + entrypoints when recording is active.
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

	// Scans PowerPC code memory (`[textStart, textStart + textSize)`) for function entrypoints
	// (standard Wii U GHS/PowerPC prologues: `mflr r0` + `stwu r1, -N(r1)` and direct `bl` targets).
	std::vector<uint32_t> DiscoverPowerPCFunctions(uint32_t textStart, uint32_t textSize);

	// Runs an AOT CPU compilation pass over the loaded RPX `.text` region and writes
	// `<cachePath>/orange_packs/<titleId>/orange_code.bin`.
	bool BuildAotCpuCacheFromLoadedMemory(
		uint64_t titleId,
		uint32_t textStart,
		uint32_t textSize,
		const std::string& rpxSha256,
		AotCpuBuildStats& outStats,
		const CpuProgressCallback& progressCb,
		const std::atomic<bool>& cancelFlag);
} // namespace OrangeAot
