# Building the Runtime source

The source contains TypeScript/PixiJS/Three.js/Cocos/LayaAir, native C#/Unity, C++/Godot/Unreal and Lua/TapTap Maker families. Development
tests, benchmarks and examples are not required by the public source build.

Existing source installs that use the former language/engine paths (including Unity local packages) can keep their project settings. Run `node restore-install-paths.mjs` once in this checkout to link those paths to the top-level adapters. The helper leaves existing directories untouched. If Git left local files at an old path, move that directory aside first. On a fresh install, use the top-level paths below. Unity Git URLs that follow a branch should use the new package subdirectory; a URL pinned to an older commit keeps its original path.

## TypeScript and PixiJS

Use Node.js 20+ and pnpm 11.1.1. PixiJS 8.18.1 is the adapter's exact peer and build
dependency. Run from the repository root:

```powershell
pnpm install --frozen-lockfile
pnpm --dir cane-ts build
```

Outputs are under `cane-ts/cane-core/dist/` and `cane-pixi-v8/dist/`.
The Pixi IIFE is `cane-pixi-v8/dist/iife/cane-pixi-v8.min.js`; it includes
Core and expects PixiJS to be loaded separately.

To build Core alone:

```powershell
pnpm --dir cane-ts --filter @cane-runtime/core build
```

For the default workspace TypeScript check, run `pnpm --dir cane-ts typecheck`.
The optional LayaAir package has a separate SDK-dependent build below.
No other engine SDK, .NET SDK or native compiler is needed for these packages.
Keep generated output on the workspace's permitted build drive.

See the [Core guide](../cane-ts/cane-core/README.md) and
[PixiJS guide](../cane-pixi-v8/README.md) for integration.

## Three.js

Run `pnpm --dir cane-ts --filter @cane-runtime/three build` to build the adapter and
Core. The ESM entry and TypeScript declarations are in `cane-three/dist/`.
The package uses Three.js r184 as a peer. See the [Three.js guide](../cane-three/README.md).

## TapTap Maker and standalone Lua

Use Lua 5.4 for standalone Core. For Maker, copy the Core modules and the adapter's
scripts and assets into the game project. The [UrhoX integration guide](../cane-urhox/README.md)
covers resource groups, loading, playback and scene integration.

## Cocos Creator

The Cocos adapter uses the same Core and the pinned Creator 3.8.8 declarations.
From the repository root:

```powershell
pnpm --dir cane-ts --filter @cane-runtime/cocos-3.8.8 build
pnpm --dir cane-ts --filter @cane-runtime/cocos-3.8.8 bundle
```

Copy `cane-cocos-3.8.8/dist/extension` to the Creator project's
`extensions/cane-runtime`, then enable the extension. The bundle includes Core,
the editor importer, rendering effect and native batch plugin. It has no runtime
dependency on local tests, examples or the Cane editor. Creator compiles the
included native plugin with a native application; its optional Linear integration
uses that plugin. Web builds do not require a native compiler.

See the [Cocos guide](../cane-cocos-3.8.8/README.md) for prefab import,
playback, color configuration and the verified backend scope.

## LayaAir

Install LayaAir 3.4.1, then run from the repository root:

```powershell
$env:LAYAAIR_SDK = "E:/LayaAirIDE/resources/engine"
pnpm --dir cane-ts --filter @cane-runtime/layaair-3.4.1 prepare:sdk
pnpm --dir cane-ts --filter @cane-runtime/layaair-3.4.1 build
pnpm --dir cane-ts --filter @cane-runtime/layaair-3.4.1 bundle
```

SDK preparation copies official declarations into the package's ignored
`.generated` directory. Output is ESM/declarations in `dist/` and an IIFE,
`dist/cane-layaair.min.js`, containing Core and the adapter. Load Laya's engine
first; the IIFE exports `Cane`. See the
[LayaAir guide](../cane-layaair-3.4.1/README.md) for game integration.

## C# and Unity

The C# Core targets .NET Standard 2.1 and C# 9. With a current .NET SDK:

```powershell
dotnet build cane-csharp/cane-core/Cane.Core.csproj -c Release
```

`cane-csharp/Directory.Build.props` places Core build intermediates and outputs
under the repository's ignored `.tmp/csharp/build/`. Keep this checkout on
the permitted build drive.

For Unity 6000.3, use Package Manager **Add package from disk** to install
`cane-csharp/cane-core/package.json`, then `cane-unity/package.json`.
For Unity 2022.3, install `cane-unity2022/package.json` after these two packages. The [Unity 2022 guide](../cane-unity2022/README.md) lists its optional integrations.
Unity compiles the C# source itself; it does not require a separate Core DLL,
Rust, a native plugin or an external .NET SDK.

Install URP, UI Toolkit or Addressables adapters as needed. Their installation,
dependencies and runtime use are described in the [C# family guide](../cane-csharp/README.md).

## C++ and Godot

Use CMake 3.20+ with C and C++17 compilers. The C++ standard library needs floating-point `std::from_chars`:

```powershell
cmake -S cane-cpp -B .tmp/cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build .tmp/cpp/build --config Release --parallel
```

This builds the engine-independent `Cane::Core` target. Godot is optional: enable
`CANE_BUILD_GODOT` and supply a Godot 4.5 `godot-cpp` checkout through
`CANE_GODOT_CPP_SOURCE`. See the [Godot build guide](../cane-godot/README.md#build)
for SDK, CRT, precision and library placement. Core does not require Godot or another
language runtime. Local tests and comparison assets are not build dependencies.

## Unreal Engine

The [Unreal guide](../cane-unreal/README.md) describes the native plugin,
Core static-library placement, import and scene/UMG playback. Build Core for the
same target and C runtime as Unreal (`MultiThreadedDLL` for the validated Win64
build). Enable `Cane` and add `CaneRuntime` to the game module's dependencies.
Projects using Unreal UMG APIs directly also need their usual `UMG` dependency.
`CaneEditor` handles import and default material creation and is excluded from
packaged games. The plugin reads exported `.json` and `.caneb` files directly.
