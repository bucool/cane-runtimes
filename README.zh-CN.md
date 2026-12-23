# Cane Runtimes

[English](README.md) | **简体中文**

在游戏中播放 Cane 编辑器导出的骨骼动画。运行时直接读取 `.json` 或 `.caneb` 动画文件及其图集。编辑器打开 `project.cane`，游戏加载导出的骨骼文件，例如 `Hero.caneb`。各语言的 Core 负责计算动画，各引擎适配器用引擎自己的渲染和资源接口显示结果。

| 语言 Core | 引擎适配器 |
| --- | --- |
| [TypeScript](cane-ts/cane-core/README.zh-CN.md) | [PixiJS](cane-pixi-v8/README.zh-CN.md)、[Three.js](cane-three/README.zh-CN.md)、[Cocos Creator](cane-cocos-3.8.8/README.zh-CN.md)、[LayaAir](cane-layaair-3.4.1/README.zh-CN.md) |
| [C#](cane-csharp/cane-core/README.md) | [Unity 6](cane-unity/README.md)、[Unity 2022.3](cane-unity2022/README.md)，可选 [URP](cane-unity-urp/README.md)、[UI Toolkit](cane-unity-uitoolkit/README.md) 和 [Addressables](cane-unity-addressables/README.md) |
| [C++](cane-cpp/README.zh-CN.md) | [Godot](cane-godot/README.zh-CN.md)、[Unreal Engine](cane-unreal/README.zh-CN.md) |
| [Lua](cane-lua/cane-core/README.md) | [TapTap Maker / UrhoX](cane-urhox/README.zh-CN.md) |

## 从源码安装

- **TypeScript**。在仓库根目录运行 `pnpm install --frozen-lockfile`。四个引擎共用 `@cane-runtime/core`。各引擎指南提供 npm 安装包、浏览器构建或引擎扩展的安装方式。
- **Unity**。在 Package Manager 中从磁盘依次添加 `cane-csharp/cane-core/package.json` 和 `cane-unity/package.json`，再按需安装可选包。
- **Godot 和 Unreal Engine**。按目标平台构建 C++ Core。Godot 加载 GDExtension，Unreal 通过 `Cane` 插件链接 Core。库文件的放置位置见对应引擎指南。
- **TapTap Maker**。将 Lua 模块、UrhoX 脚本和渲染资源复制到游戏工程的对应目录。

引擎目录与语言目录在仓库根目录并列。已有项目如引用早期的本地引擎目录，可在源码检出中运行 `node restore-install-paths.mjs` 恢复对应路径。

另见[源码构建说明](docs/BUILDING.md)、[引擎支持范围](docs/COMPATIBILITY.md)和[运行时与动画格式规范](specification/README.md)。

## 许可证

Cane Runtimes 采用 [MIT 许可证](LICENSE)。第三方组件保留各自的许可证，详见 [puff](cane-cpp/cane-core/src/puff/puff.h) 和 [godot-cpp](cane-godot/THIRD_PARTY.md) 的声明。
