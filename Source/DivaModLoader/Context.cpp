#include "Context.h"

#include "CodeLoader.h"
#include "DatabaseLoader.h"
#include "FileLoader.h"
#include "ModLoader.h"
#include "Patches.h"
#include "SaveData.h"
#include "SigScan.h"
#include "SpriteLoader.h"
#include "StrArray.h"
#include "Utilities.h"
#include "PvLoader.h"
#include "ThumbnailLoader.h"

#include <atomic>
#include <mutex>

static HMODULE g_selfModule = nullptr;
using DirectInput8CreateDelegate = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
static std::atomic<DirectInput8CreateDelegate> originalDirectInput8Create{ nullptr };

static void resolveOriginalDirectInput8()
{
    static std::mutex resolveMutex;
    const std::lock_guard<std::mutex> lock(resolveMutex);
    if (originalDirectInput8Create.load() != nullptr)
        return;

    wchar_t systemPath[MAX_PATH];
    const UINT length = GetSystemDirectoryW(systemPath, _countof(systemPath));
    if (length == 0 || length >= _countof(systemPath))
        return;

    const std::wstring originalPath = std::wstring(systemPath, length) + L"\\dinput8.dll";
    const HMODULE original = LoadLibraryW(originalPath.c_str());
    if (original != nullptr && original != g_selfModule)
    {
        const auto entryPoint = (DirectInput8CreateDelegate)GetProcAddress(original, "DirectInput8Create");
        if (entryPoint != nullptr)
        {
            originalDirectInput8Create.store(entryPoint);
            return; // Keep the module loaded while its entry point is in use.
        }
    }

    if (original != nullptr)
        FreeLibrary(original);
}

extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE hinst, DWORD dwVersion, REFIID riidltf, LPVOID* ppvOut, LPUNKNOWN punkOuter)
{
    auto original = originalDirectInput8Create.load();
    if (original == nullptr)
    {
        resolveOriginalDirectInput8();
        original = originalDirectInput8Create.load();
    }

    if (original == nullptr)
    {
        LOG("%s", "Failed to resolve the system dinput8.dll DirectInput8Create entry point.")
        return E_FAIL;
    }

    return original(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

// DllMain: Do the least amount of work possible. We don't want to run into loader locks.
// CRT: Load mods before MM+'s CRT initializer. This lets DLL mods hook into C/C++ initializers using PreInit function.
// WinMain: Call Init and PostInit functions of DLL mods.

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_selfModule = instance;
        Context::preInit();
    }

    return TRUE;
}

SIG_SCAN
(
    sigCrtMain,
    0x140978288,
    "\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x30\xB9", 
    "xxxxxxxxxxx"
);

HOOK(int, WINAPI, CrtMain, sigCrtMain(), HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
    Context::init();

    return originalCrtMain(hInstance, hPrevInstance, lpCmdLine, nShowCmd);
}

SIG_SCAN
(
    sigWinMain,
    0x140978389,
    "\xE8\xCC\xCC\xCC\xCC\x8B\xD8\xE8\xCC\xCC\xCC\xCC\x84\xC0\x74\x50", 
    "x????xxx????xxxx"
); // call to function, E8 ?? ?? ?? ??

HOOK(int, WINAPI, WinMain, readInstrPtr(sigWinMain(), 0, 0x5), HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
    Context::postInit();

    return originalWinMain(hInstance, hPrevInstance, lpCmdLine, nShowCmd);
}

void Context::preInit()
{
    if (!sigValid)
    {
        MessageBoxW(nullptr, L"Failed to install mod loader (game version is possibly unsupported)", L"DIVA Mod Loader", MB_ICONERROR);
        return;
    }

    INSTALL_HOOK(CrtMain);
}

void Context::init()
{
    resolveOriginalDirectInput8();

    if (!Config::init())
        return;

    if (Config::enableDebugConsole)
    {
        if (!GetConsoleWindow())
            AllocConsole();

        freopen("CONOUT$", "w", stdout);
    }

    Patches::init();
    ModLoader::init();
    CodeLoader::init();
    FileLoader::init();
    SaveData::init();
    StrArray::init();
    SpriteLoader::init();
    DatabaseLoader::init();

    INSTALL_HOOK(WinMain);
}

void Context::postInit()
{
    CodeLoader::postInit();
    PvLoader::init();
    ThumbnailLoader::init();
}
