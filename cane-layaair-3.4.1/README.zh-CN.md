# LayaAir 3.4.1

[English](README.md)

在仓库根目录安装工作区依赖。将 `LAYAAIR_SDK` 指向 LayaAir 3.4.1 安装中的 `resources/engine`。在仓库根目录执行以下命令。

```sh
pnpm --dir cane-layaair-3.4.1 prepare:sdk
pnpm --dir cane-layaair-3.4.1 build
pnpm --dir cane-layaair-3.4.1 bundle
```

TypeScript 工程可使用 ESM 包。在浏览器直接加载时，先加载 Laya，再加载 `dist/cane-layaair.min.js`。[场景、UI 与资源加载](README.md)
