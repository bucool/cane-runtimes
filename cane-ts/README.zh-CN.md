# TypeScript 运行时

[English](README.md) | **简体中文**

[`@cane-runtime/core`](cane-core/README.zh-CN.md) 加载 Cane 导出文件，计算动画、约束、皮肤和最终几何。[PixiJS](../cane-pixi-v8/README.zh-CN.md)、[Three.js](../cane-three/README.zh-CN.md)、[Cocos Creator](../cane-cocos-3.8.8/README.zh-CN.md) 和 [LayaAir](../cane-layaair-3.4.1/README.zh-CN.md) 共用这个包。

在仓库根目录运行 `pnpm install --frozen-lockfile`，然后运行 `pnpm --dir cane-ts build` 构建 Core、PixiJS、Three.js 和 Cocos。单独构建 LayaAir 时需要官方 SDK 的类型声明。各引擎的打包说明见[源码构建指南](../docs/BUILDING.md)。
