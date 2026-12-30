// The client plays a power without waiting for the server. When the server refuses the press, its values never changed,
// so it sends nothing that would correct what the client already did on its own:
//  - Effects that spend a resource through an eval (for example SpendEndurance100PctCombo: Black Widow, Moon Knight, Captain
//    Marvel, Wolverine, Beast) have emptied the client's resource. The server still has it full, so it never refills it.
//  - The client has started the cooldown, and keeps it when the refusal says "on cooldown".
//  - A power with charges: clearing the cooldown also counts as a finished recharge, so every refused press gives the client
//    a charge the server does not have. The button then looks ready when it is not.
// Normal power costs do not have this problem: the client never pays them and shows the value the server sends.
// These hooks make the evals work the same way for every hero, and clear the cooldown on every refusal,
// except while charges are recharging: that timer runs on the server too and stays.
#include "PowerDesync.h"

#include <cstdint>
#include <cstring>

#include "windows.h"

namespace Tbue::PowerDesync
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
constexpr uint64_t kRunActivateEval = 0x1A12F30;     // Power::runActivateEval(this, EvalContextData&) -> bool
constexpr uint64_t kRunAssignProp = 0x171E4E0;       // Eval::runAssignProp(EvalVar* result, const AssignPropPrototype*, EvalContextData&)
constexpr uint64_t kOnActivationFailed = 0x1A19560;  // CPower::OnActivationFailed(this, PowerUseResult)
constexpr uint64_t kShouldReplenish = 0x1A15360;     // Power::shouldReplenishCharges(this) -> bool: has charges, and fewer than the maximum
constexpr uint64_t kGameDatabasePtr = 0x2C5C0E8;     // GameDatabase singleton pointer

constexpr uint32_t kAssignPropIdOffset = 0x68;       // AssignPropPrototype::Prop
constexpr uint32_t kPropertyTableOffset = 0x388;     // GameDatabase -> PropertyInfoTable
constexpr uint32_t kPropertyInfoSize = 0x218;
constexpr uint32_t kPropertyEnumShift = 53;
constexpr uint64_t kEndurance = 377;
constexpr uint64_t kSecondaryResource = 835;

constexpr int32_t kResultCooldown = 1;               // PowerUseResult::Cooldown, the one reason that keeps the cooldown
constexpr int32_t kResultGenericError = 17;

constexpr uint8_t kRunActivateEvalStart[] = { 0x40, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00 };
constexpr uint8_t kRunAssignPropStart[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x41, 0x56, 0x48, 0x8B, 0xEC, 0x48, 0x81, 0xEC, 0x80 };
constexpr uint8_t kOnActivationFailedStart[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x83, 0x79, 0x18, 0x00 };

constexpr uint8_t kShouldReplenishStart[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x8B, 0xF9 };
constexpr uint32_t kPowerOwnerOffset = 0x18;

struct EvalVar
{
    int32_t type;
    int32_t pad;
    uint64_t value;
};

using RunActivateEvalFn = uint8_t(__fastcall*)(void* power, void* context);
using RunAssignPropFn = EvalVar*(__fastcall*)(EvalVar* result, const uint8_t* proto, void* context);
using OnActivationFailedFn = void(__fastcall*)(void* power, int32_t reason);
using ShouldReplenishFn = uint8_t(__fastcall*)(void* power);

RunActivateEvalFn g_runActivateEval = nullptr;
RunAssignPropFn g_runAssignProp = nullptr;
OnActivationFailedFn g_onActivationFailed = nullptr;
ShouldReplenishFn g_shouldReplenish = nullptr;
uint8_t* g_base = nullptr;

thread_local int t_activating = 0;

bool HasName(uint64_t property, const char* expected)
{
    const uint8_t* database = *reinterpret_cast<uint8_t**>(g_base + kGameDatabasePtr);
    const uint8_t* table = database ? *reinterpret_cast<uint8_t* const*>(database + kPropertyTableOffset) : nullptr;
    const uint8_t* infos = table ? *reinterpret_cast<uint8_t* const*>(table + 8) : nullptr;
    if (!infos)
        return false;

    const uint8_t* info = infos + property * kPropertyInfoSize;
    const char* name = *reinterpret_cast<const char* const*>(info + 0x40);
    if (!name)
        name = *reinterpret_cast<const uint64_t*>(info + 0x20) < 0x10 ? reinterpret_cast<const char*>(info + 8) : *reinterpret_cast<const char* const*>(info + 8);

    char found[64] = {};
    SIZE_T read = 0;
    ReadProcessMemory(GetCurrentProcess(), name, found, std::strlen(expected) + 1, &read);
    const bool same = std::strcmp(found, expected) == 0;
    if (!same)
        Log("stuck resources: property %llu is not %s, resources are left alone", property, expected);
    return same;
}

bool PropertiesAreKnown()
{
    static const bool known = HasName(kEndurance, "Endurance") && HasName(kSecondaryResource, "SecondaryResource");
    return known;
}

uint8_t __fastcall RunActivateEval(void* power, void* context)
{
    ++t_activating;
    const uint8_t result = g_runActivateEval(power, context);
    --t_activating;
    return result;
}

EvalVar* __fastcall RunAssignProp(EvalVar* result, const uint8_t* proto, void* context)
{
    if (t_activating > 0 && proto)
    {
        const uint64_t property = *reinterpret_cast<const uint64_t*>(proto + kAssignPropIdOffset) >> kPropertyEnumShift;
        if ((property == kEndurance || property == kSecondaryResource) && PropertiesAreKnown())
        {
            // What the game returns after a successful assignment. The value itself comes from the server.
            result->type = 1;
            result->pad = 0;
            result->value = 1;
            return result;
        }
    }

    return g_runAssignProp(result, proto, context);
}

void __fastcall OnActivationFailed(void* power, int32_t reason)
{
    const bool hasOwner = power && *reinterpret_cast<void**>(static_cast<uint8_t*>(power) + kPowerOwnerOffset);
    if (hasOwner && g_shouldReplenish(power))
        reason = kResultCooldown;
    else if (reason == kResultCooldown)
        reason = kResultGenericError;

    g_onActivationFailed(power, reason);
}

}  // namespace

void Setup(Feature& feature)
{
    // A different build of the game: leave it alone.
    if (!feature.Expect(kRunActivateEval, kRunActivateEvalStart, sizeof(kRunActivateEvalStart)) ||
        !feature.Expect(kRunAssignProp, kRunAssignPropStart, sizeof(kRunAssignPropStart)) ||
        !feature.Expect(kOnActivationFailed, kOnActivationFailedStart, sizeof(kOnActivationFailedStart)) ||
        !feature.Expect(kShouldReplenish, kShouldReplenishStart, sizeof(kShouldReplenishStart)))
        return;

    g_base = static_cast<uint8_t*>(static_cast<void*>(GetModuleHandleW(nullptr)));

    g_shouldReplenish = reinterpret_cast<ShouldReplenishFn>(Api()->GetPointer(kShouldReplenish));

    feature.Hook(Api()->GetPointer(kRunActivateEval), &RunActivateEval, &g_runActivateEval);
    feature.Hook(Api()->GetPointer(kRunAssignProp), &RunAssignProp, &g_runAssignProp);
    feature.Hook(Api()->GetPointer(kOnActivationFailed), &OnActivationFailed, &g_onActivationFailed);
}

}  // namespace Tbue::PowerDesync
