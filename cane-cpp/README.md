# Cane C++ runtimes

Native C++17 implementation of the [runtime contract](../specification/runtime/RUNTIME.md).
This family supplies the engine-independent Core, Godot GDExtension and Unreal plugin as source packages.

- `cane-core`: engine-independent decoding, animation, constraints and final geometry.
- [cane-godot](../cane-godot/README.md): Godot GDExtension resources, nodes and rendering over Core output.
- [cane-unreal](../cane-unreal/README.md): Unreal Engine resources, Blueprint controls, scene/UMG rendering and mounts over the same Core.

Core has no Godot, Unreal, editor or Rust dependencies. Engine adapters compile the
same Core source for their target platform. `.json` or `.caneb` files and texture
files are the input.

Build Core with CMake, choosing an output directory outside the source tree:

```sh
cmake -S cane-cpp -B .tmp/cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build .tmp/cpp/build --parallel
```

The C++ standard library must implement floating-point `std::from_chars`.
Windows development currently uses Visual Studio 2022 (MSVC 19.44), x64, Release;
with a multi-configuration generator, add `--config Release` to the build command.

Tests are optional local development files. They are not required to build Core.
The Godot guide documents its SDK configuration and current integration surface.
See [Core integration](docs/CORE.md) for loading, frame evaluation, ownership and
runtime controls.
