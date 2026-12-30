#include "DifficultyTiers.h"

#include <cstring>

namespace Tbue::DifficultyTiers
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
struct ByteEdit { uint64_t rva; uint8_t expected; uint8_t value; };
constexpr ByteEdit kByteEdits[] =
{
    { 0x1985F12, 0x07, 0x1F },  // default access mask (3 bits -> 5 bits)
    { 0x1985F7D, 0x03, 0x05 },  // number of difficulties in the selector
    { 0x198647D, 0x03, 0x05 },  // its button loop
    { 0x159FBC4, 0x03, 0x05 },  // size of the enum-to-tier table
    { 0x15701C5, 0x03, 0x05 },  // the two limits in ConstrainDifficulty
    { 0x15701D1, 0x03, 0x05 },
};

constexpr uint64_t kEnumTablePointer = 0x2AD18F0;  // the DifficultyTier enum's pointer to its name table
constexpr uint64_t kEnumCount = 0x2AD18FC;         // its count, written by the static initializer at 0x583B80
constexpr uint64_t kOriginalTable = 0x2459370;     // { Green, Red, Cosmic }
constexpr uint64_t kInitializerDisp1 = 0x583B85;   // cmp [rip+disp32], 0  -> table + 8
constexpr uint64_t kInitializerDisp2 = 0x583B8E;   // lea rax, [rip+disp32] -> table + 8
constexpr uint64_t kNewTable = 0x2929340;          // unused, zeroed bytes that belong to the executable
constexpr uint64_t kNameGreen = 0x245A3F4;
constexpr uint64_t kNameRed = 0x245A3FC;
constexpr uint64_t kNameCosmic = 0x245A400;

struct EnumEntry { int32_t value; int32_t pad; uint64_t name; };

struct NewTable
{
    EnumEntry entries[5];
    uint8_t gap[0x10];
    char cosmicTier[0x10];
    char omegaTier[0x30];
};
static_assert(sizeof(NewTable) == 0xA0 && offsetof(NewTable, cosmicTier) == 0x60 && offsetof(NewTable, omegaTier) == 0x70);

uint64_t Address(uint64_t rva) { return reinterpret_cast<uint64_t>(Api()->GetPointer(rva)); }

int32_t Distance(uint64_t dispRva, uint64_t target) { return static_cast<int32_t>(static_cast<int64_t>(target) - static_cast<int64_t>(dispRva + 4)); }

// The game reads the difficulty prototypes before it loads plugins. Its own three names are all it knows by then, so the two extra tiers
// come out as 0 (Normal). They are put right in Apply, and regions that were read that early are put right when they are used.
constexpr uint64_t kGameDatabase = 0x2C5C0E8;
constexpr uint64_t kGetGlobals = 0x1689D80;          // Globals* (GameDatabase*)
constexpr uint64_t kResizeTierTable = 0x1614BB0;     // vector<DifficultyTierPrototype*>::resize
constexpr uint64_t kGetPrototype = 0x158E290;        // Prototype* (DataDirectory*, const PrototypeId*)
constexpr uint64_t kConstrainDifficulty = 0x1570190; // PrototypeId* (PrototypeId* out, Region*, DifficultyTier*)
constexpr uint64_t kSendDifficultyData = 0x1985EE0;  // fills the selector: (x, movie data, Region*)

constexpr size_t kDataDirectory = 0x380;             // in GameDatabase
constexpr size_t kGlobalsTiers = 0x1C0;              // vector<DifficultyTierPrototype*>*
constexpr size_t kGlobalsTierTable = 0x490;          // vector<DifficultyTierPrototype*>, by tier number
constexpr size_t kTierNumber = 0x5C;                 // in DifficultyTierPrototype
constexpr size_t kRegionAccess = 0x60;               // vector<PrototypeId>*
constexpr size_t kRegionTiers = 0x230;               // vector<int>, the tier number of each entry above
constexpr size_t kRegionTierMask = 0x260;

constexpr size_t kTierCount = 5;

template <typename T>
struct GameVector { T* begin; T* end; T* capacity; size_t Count() const { return static_cast<size_t>(end - begin); } };

template <typename T>
T& Field(void* object, size_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }

bool s_active = false;

uint8_t* Database() { return *reinterpret_cast<uint8_t**>(Address(kGameDatabase)); }

// The difficulties in the game data, or null when the data does not list all five (an older or a stock patch.sip).
GameVector<uint8_t*>* DataTiers()
{
    uint8_t* database = Database();
    uint8_t* globals = database ? reinterpret_cast<uint8_t* (*)(uint8_t*)>(Address(kGetGlobals))(database) : nullptr;
    auto* tiers = globals ? Field<GameVector<uint8_t*>*>(globals, kGlobalsTiers) : nullptr;
    if (tiers == nullptr || tiers->Count() != kTierCount)
        return nullptr;

    for (size_t i = 0; i < kTierCount; ++i)
    {
        uint8_t* tier = tiers->begin[i];
        if (tier == nullptr)
            return nullptr;
        const int32_t number = Field<int32_t>(tier, kTierNumber);
        if (number != static_cast<int32_t>(i) && !(i >= 3 && number == 0))
            return nullptr;
    }
    return tiers;
}

void RepairRegion(uint8_t* region)
{
    if (!s_active || region == nullptr)
        return;
    auto* access = Field<GameVector<uint64_t>*>(region, kRegionAccess);
    auto& mask = Field<uint32_t>(region, kRegionTierMask);

    // A region without a list allows every difficulty, which was three when it was read.
    if (access == nullptr)
    {
        if (mask == 0x07)
            mask = 0x1F;
        return;
    }

    auto& numbers = Field<GameVector<int32_t>>(region, kRegionTiers);
    if (access->Count() == 0 || access->Count() != numbers.Count())
        return;

    void* directory = Field<void*>(Database(), kDataDirectory);
    uint32_t newMask = 0;
    for (size_t i = 0; i < numbers.Count(); ++i)
    {
        uint8_t* tier = reinterpret_cast<uint8_t* (*)(void*, const uint64_t*)>(Address(kGetPrototype))(directory, &access->begin[i]);
        if (tier == nullptr)
            return;
        numbers.begin[i] = Field<int32_t>(tier, kTierNumber);
        newMask |= 1u << (numbers.begin[i] & 31);
    }
    mask = newMask;
}

uint64_t* (*s_constrainOriginal)(uint64_t*, uint8_t*, uint8_t*) = nullptr;
uint64_t* ConstrainDifficulty(uint64_t* result, uint8_t* region, uint8_t* tier)
{
    RepairRegion(region);
    return s_constrainOriginal(result, region, tier);
}

uint64_t (*s_sendDataOriginal)(void*, void*, uint8_t*) = nullptr;
uint64_t SendDifficultyData(void* self, void* data, uint8_t* region)
{
    RepairRegion(region);
    return s_sendDataOriginal(self, data, region);
}

}  // namespace

void SetupRegions(Feature& regions, Feature& feature)
{
    if (!feature.IsOn())
    {
        regions.Fail("the difficulty tiers are off");
        return;
    }
    regions.Hook(Api()->GetPointer(kConstrainDifficulty), &ConstrainDifficulty, &s_constrainOriginal);
    regions.Hook(Api()->GetPointer(kSendDifficultyData), &SendDifficultyData, &s_sendDataOriginal);
    if (!regions.IsOn())
        feature.Fail("the region hooks are not available");
}

void Apply(const Feature& feature)
{
    GameVector<uint8_t*>* tiers = feature.IsOn() ? DataTiers() : nullptr;
    if (tiers == nullptr)
        return;

    uint8_t* globals = reinterpret_cast<uint8_t* (*)(uint8_t*)>(Address(kGetGlobals))(Database());
    auto& table = Field<GameVector<uint8_t*>>(globals, kGlobalsTierTable);
    reinterpret_cast<void (*)(GameVector<uint8_t*>*, size_t)>(Address(kResizeTierTable))(&table, kTierCount);
    for (size_t i = 0; i < kTierCount; ++i)
    {
        Field<int32_t>(tiers->begin[i], kTierNumber) = static_cast<int32_t>(i);
        table.begin[i] = tiers->begin[i];
    }
    s_active = true;
}

void Setup(Feature& feature)
{
    if (DataTiers() == nullptr)
    {
        feature.Fail("this patch.sip does not list the Cosmic and Omega tiers");
        return;
    }

    NewTable table = {};
    const NewTable zeroes = {};
    table.entries[0] = { 0, 0, Address(kNameGreen) };
    table.entries[1] = { 1, 0, Address(kNameRed) };
    table.entries[2] = { 2, 0, Address(kNameCosmic) };
    table.entries[3] = { 3, 0, Address(kNewTable + offsetof(NewTable, cosmicTier)) };
    table.entries[4] = { 4, 0, Address(kNewTable + offsetof(NewTable, omegaTier)) };
    strcpy_s(table.cosmicTier, "CosmicTier");
    strcpy_s(table.omegaTier, "OmegaTier");
    feature.Patch(kNewTable, &zeroes, &table, sizeof(table));

    const uint64_t oldPointer = Address(kOriginalTable);
    const uint64_t newPointer = Address(kNewTable);
    feature.Patch(kEnumTablePointer, &oldPointer, &newPointer, sizeof(newPointer));

    for (const uint64_t disp : { kInitializerDisp1, kInitializerDisp2 })
    {
        const int32_t before = Distance(disp, kOriginalTable + 8);
        const int32_t after = Distance(disp, kNewTable + 8);
        feature.Patch(disp, &before, &after, sizeof(after));
    }

    // 0 while the initializer has not run yet (it will count the new table), 3 when it has.
    int32_t count = 0;
    Api()->Read(Api()->GetPointer(kEnumCount), &count, sizeof(count));
    if (count != 0)
    {
        const int32_t three = 3;
        const int32_t five = 5;
        feature.Patch(kEnumCount, &three, &five, sizeof(five));
    }

    for (const ByteEdit& edit : kByteEdits)
        feature.Patch(edit.rva, &edit.expected, &edit.value, 1);
}

}  // namespace Tbue::DifficultyTiers
