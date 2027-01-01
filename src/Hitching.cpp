#include "Hitching.h"

// The idea and the addresses are from Mekanation's MHO Master Patch (SkipStreamingGC in its graphics proxy).
//
// While the hero runs through a big map, UWorld::UpdateLevelStreaming asks for a garbage collection each time a map cell finished
// unloading, and the next frame stands still while it runs. The engine also collects on its own timer, so that call can go.
// The same function starts no new cells while unloaded ones wait for the collection. Without the call they would wait for the timer,
// so that check always says yes.

namespace Tbue::Hitching
{

namespace
{

constexpr uint64_t kLoadGate = 0xE4D005;        // xor r12d,r12d ; jmp +6 ; mov r12d,1
constexpr uint64_t kCollectCall = 0xE4D061;     // call ForceGarbageCollection, which sets the timer to its end
constexpr uint64_t kForceCollection = 0xBDDB30;

}  // namespace

void Setup(Feature& feature)
{
    static const uint8_t gate[] = { 0x45, 0x33, 0xE4, 0xEB, 0x06, 0x41, 0xBC, 0x01, 0x00, 0x00, 0x00 };
    static const uint8_t open[] = { 0xEB, 0x03, 0x90, 0xEB, 0x06, 0x41, 0xBC, 0x01, 0x00, 0x00, 0x00 };  // jmp to the mov
    static const uint8_t call[] = { 0xE8, 0xCA, 0x0A, 0xD9, 0xFF };
    static const uint8_t nothing[] = { 0x0F, 0x1F, 0x44, 0x00, 0x00 };

    if (!feature.ExpectCall(kCollectCall, kForceCollection))
        return;

    feature.Patch(kLoadGate, gate, open, sizeof(gate));
    feature.Patch(kCollectCall, call, nothing, sizeof(call));
}

}  // namespace Tbue::Hitching
