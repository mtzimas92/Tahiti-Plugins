// While the player moves through a large zone, map cells are loaded and unloaded all the time. Each time a cell has finished
// unloading, the level streaming update (UWorld::UpdateLevelStreaming) asks for a full garbage collection right away:
//
//     xor  r12d, r12d            ; bAllowLevelLoadRequests = false ...
//     jmp  +6
//     mov  r12d, 1               ; ... or true when no unloaded cell is waiting to be purged
//     ...
//     xor  edx, edx
//     mov  rcx, [rax]
//     call AWorldInfo::ForceGarbageCollection(FALSE)
//
// A full collection walks every object on the game thread, which shows as a short freeze (13 to 23 ms in Midtown, every few
// seconds). This removes that one call. The engine's own timer (TimeBetweenPurgingPendingKillObjects, 60 seconds) still collects.
//
// With the call gone, the flag above would keep new cells from loading until that timer runs, so its first instruction
// becomes a jump to "mov r12d, 1": loading is always allowed.
#include "StreamingGc.h"

#include <cstdint>
#include <cstring>

namespace Tbue::StreamingGc
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
constexpr uint64_t kLoadGate = 0xE4D005;                // xor r12d, r12d
constexpr uint64_t kForcedCollection = 0xE4D061;        // the call
constexpr uint64_t kForceGarbageCollection = 0xBDDB30;  // AWorldInfo::ForceGarbageCollection(UBOOL bFullPurge)

}  // namespace

void Setup(Feature& feature)
{
    static const uint8_t gate[] = { 0x45, 0x33, 0xE4, 0xEB, 0x06, 0x41, 0xBC, 0x01, 0x00, 0x00, 0x00 };  // xor r12d,r12d ; jmp +6 ; mov r12d,1
    static const uint8_t gateOpen[] = { 0xEB, 0x03, 0x90 };                                              // jmp +3 ; nop
    static const uint8_t leadIn[] = { 0x33, 0xD2, 0x48, 0x8B, 0x08 };                                    // xor edx,edx ; mov rcx,[rax]
    static const uint8_t noCall[] = { 0x0F, 0x1F, 0x44, 0x00, 0x00 };                                    // 5-byte nop

    // A graphics mod that is loaded earlier (the MHO graphics proxy) can make the same change.
    uint8_t current[sizeof(gateOpen)];
    if (Api()->Read(Api()->GetPointer(kLoadGate), current, sizeof(current)) && std::memcmp(current, gateOpen, sizeof(current)) == 0)
        return feature.Fail("another mod has already made this change");

    if (!feature.Expect(kLoadGate, gate, sizeof(gate)) || !feature.Expect(kForcedCollection - sizeof(leadIn), leadIn, sizeof(leadIn))
        || !feature.ExpectCall(kForcedCollection, kForceGarbageCollection))
        return;

    uint8_t call[5] = { 0xE8 };
    const int32_t distance = static_cast<int32_t>(static_cast<int64_t>(kForceGarbageCollection) - static_cast<int64_t>(kForcedCollection + 5));
    std::memcpy(call + 1, &distance, sizeof(distance));

    // The gate first: "loading always allowed, collection still forced" is a harmless state, the other way round is not.
    feature.Patch(kLoadGate, gate, gateOpen, sizeof(gateOpen));
    feature.Patch(kForcedCollection, call, noCall, sizeof(noCall));
}

}  // namespace Tbue::StreamingGc
