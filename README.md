# DIVA Mod Loader (arm64 branch)

Fork of [DIVA Mod Loader](https://github.com/blueskythlikesclouds/DivaModLoader) (`v0.0.16`) for Hatsune Miku: Project DIVA Mega Mix+ with ARM64EC Proton support (Armada OS and similar ARM64 Linux setups).

`master` stays synced with upstream. ARM64EC changes and dual-version release builds live on the `arm64` branch.

## Why an ARM64EC build is needed

Under ARM64EC Proton (`Proton 11.0 (ARM64)`, `proton-cachyos-arm64`), `DivaMegaMix.exe`, `dinput8.dll`, and DLL mods run as x86_64 code under FEX, while Wine system DLLs and DXVK (`d3d11.dll`, `dxgi.dll`) run as native ARM64EC code.

Upstream DML calls x64 Microsoft Detours (`DetourAttach`) on `d3d11!D3D11CreateDeviceAndSwapChain` and `dxgi!IDXGISwapChain::Present` / `ResizeBuffers`. Writing x86_64 jump opcodes into ARM64EC functions crashes the game on the first frame with `0xc000001d` (`EXCEPTION_ILLEGAL_INSTRUCTION`).

DML still has to compile as an x64 DLL because it includes x86_64 MASM hooks, patches `DivaMegaMix.exe` directly, and loads x86_64 community DLL mods. The `DML_ARM64EC_COMPAT` build changes how DML hooks across the x64/ARM64EC boundary instead:

- `Dependencies/Helpers.h`: `INSTALL_VTABLE_HOOK` replaces the COM vtable pointer slot via `VirtualProtect` instead of calling `DetourAttach` on `dxgi.dll`. `WRITE_MEMORY` and `WRITE_NOP` call `FlushInstructionCache` so FEX drops stale translated blocks.
- `Source/DivaModLoader/CodeLoader.cpp`: Patches the `D3D11CreateDeviceAndSwapChain` IAT slot inside `DivaMegaMix.exe` instead of detouring `d3d11.dll`. RenderDoc still works because the original imported pointer is preserved.
- `Source/DivaModLoader/Context.cpp`: Loads system `dinput8.dll` lazily with a mutex/atomic guard, rejects self-handles to avoid recursion, and returns `E_FAIL` if resolution fails.
- `Source/DivaModLoader/Patches.cpp`: Resolves `steam_api64.dll` during `Patches::init()` instead of in a static initializer under the `DllMain` loader lock.

## Downloads

Each [release](../../releases) ships two x64 packages (plus standalone DLLs and PDBs):

| Package | Use on | D3D11 / DXGI hooks |
|---|---|---|
| `DivaModLoader-win-x64.zip` | Windows, Steam Deck, x86_64 Proton | Upstream `DetourAttach` |
| `DivaModLoader-arm64ec-x64.zip` | Armada OS, ARM64EC Proton (also works on Windows) | IAT hook + COM vtable slot patch (`DML_ARM64EC_COMPAT`) |

If you download a standalone DLL (`dinput8-win-x64.dll` or `dinput8-arm64ec-x64.dll`), rename it to `dinput8.dll`.

## Installation

Extract `dinput8.dll` next to `DivaMegaMix.exe`. On a fresh install, extract `config.toml` and `mods/` as well; if you already have them, replace only `dinput8.dll`.

- On Windows, no extra step is needed.
- On Steam Deck or x86_64 Linux, use `DivaModLoader-win-x64.zip` and set Steam Launch Options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.
- On Armada OS, use `DivaModLoader-arm64ec-x64.zip`, keep Steam Launch Options at `/usr/libexec/armada/armada-game-launch %command%`, and add `WINEDLLOVERRIDES` = `dinput8=n,b` in Armada Control -> Compatibility -> Environment Variables.
  If you prefer Steam Launch Options instead, put `WINEDLLOVERRIDES="dinput8=n,b"` before `/usr/libexec/armada/armada-game-launch %command%`. Putting it after fails because `armada-game-launch` passes its arguments straight to `execv`.

### Third-party DLL mods on ARM64EC

This build fixes DML's own DirectX hooks. A mod that skips DML's `D3DInit`/`OnFrame`/`OnResize` exports and runs Detours or MinHook directly on `dxgi.dll` or `d3d11.dll` will still hit `0xc000001d` on ARM64EC DXVK.

- For High Frame Rate, use the ARM64EC build from [aliceric27/diva-highframerate](https://github.com/aliceric27/diva-highframerate).
- For closed-source mods that directly inline-hook DXGI/D3D11, either disable the mod or drop x86_64 DXVK DLLs (`d3d11.dll`, `dxgi.dll`) next to `DivaMegaMix.exe` with `WINEDLLOVERRIDES="dinput8,dxgi,d3d11=n,b"`.

## Configuration

`config.toml` next to `dinput8.dll`:

```toml
enabled = true
console = false
mods = "mods"
priority = ["Example Mod 1", "Example Mod 2"]
```

- `enabled`: Turns the mod loader on or off.
- `console`: Opens a debug console window.
- `mods`: Folder containing mods.
- `priority`: Load order (first entry wins). Omit to load folders alphabetically.

Each mod folder needs its own `config.toml`:

```toml
enabled = true
include = ["."]
dll = ["TemplateMod.dll"]

name = "Template Mod"
description = "This is a template mod!"
version = "1.0"
date = "27.05.2022"
author = "Skyth"
```

Supported mod features are unchanged from upstream: `rom/` file replacement, `mod_*_db` databases, `lang2/mod_str_array.toml`, `spr_sel_pvtmb_{mod_name}.farc` thumbnails, and DLL lifecycle exports (`PreInit`, `Init`, `PostInit`, `D3DInit`, `OnFrame`, `OnResize`).

## Building

Requires Windows with Visual Studio 2022 (`v143` x64 C++ toolset and MASM):

```powershell
# Normal Windows build
msbuild .\Source\DivaModLoader.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64

# ARM64EC-compatible build
msbuild .\Source\DivaModLoader.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:Arm64EcCompat=true
```

MSBuild outputs `Source\DivaModLoader\bin\Release\DivaModLoader.dll`. Rename it to `dinput8.dll` before copying it to the game folder.

Original DIVA Mod Loader by [Skyth](https://github.com/blueskythlikesclouds/DivaModLoader). MIT License, see [LICENSE.md](LICENSE.md).
