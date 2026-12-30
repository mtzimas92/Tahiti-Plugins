#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "PluginApi.h"

namespace Tbue
{

void SetApi(const Jarvis::PluginApi* api);
const Jarvis::PluginApi* Api();

void Log(const char* format, ...);

// The folder of every file the plugin writes: Plugins\Tahiti, with the backslash at the end. The first call makes the folder
// and moves in the files that older versions kept next to the game exe. If it cannot be made, this is the exe's folder.
const wchar_t* DataFolder();

// One part of the plugin (hooks plus byte patches) that is either fully on or fully off.
// Hooks and patches are collected first, and a single failure turns the whole feature off before anything was changed.
class Feature
{
public:
    explicit Feature(const char* name) : m_name(name) {}

    template <typename T>
    void Hook(void* target, T* detour, T** original)
    {
        HookRaw(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(original));
    }

    // True when the bytes at rva are the expected ones. Otherwise the feature fails.
    bool Expect(uint64_t rva, const void* expected, size_t size);
    // True when the 5 bytes at rva are a call to target. Otherwise the feature fails.
    bool ExpectCall(uint64_t rva, uint64_t target);
    void Patch(uint64_t rva, const void* expected, const void* replacement, size_t size);
    void Fail(const char* reason);

    bool IsOn() const { return m_on; }

    void Queue();         // marks the hooks for enabling
    void WritePatches();  // after the hooks are enabled
    bool Remove();        // restores the bytes and removes the hooks; false when something could not be undone
    void Disable();       // restores the bytes and marks the hooks for disabling (at shutdown, when game code may still be inside a hook)

private:
    struct BytePatch
    {
        uint8_t* target;
        std::vector<uint8_t> original;
        std::vector<uint8_t> replacement;
        bool written;
    };

    bool RestoreBytes();
    void HookRaw(void* target, void* detour, void** original);

    const char* m_name;
    bool m_on = true;
    std::vector<void*> m_hooks;
    std::vector<BytePatch> m_patches;
};

}  // namespace Tbue
