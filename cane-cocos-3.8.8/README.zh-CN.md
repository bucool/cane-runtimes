# Cocos Creator 3.8.8

[English](README.md)

在仓库根目录安装工作区依赖后，运行 `pnpm --dir cane-cocos-3.8.8 build` 和 `pnpm --dir cane-cocos-3.8.8 bundle`。将生成的 `dist/extension` 复制到 Creator 项目的 `extensions/cane-runtime` 并启用扩展。

用编辑器的 Cane 导入命令选择 `.json` 或 `.caneb` 动画文件，将图集保留在导出时的相对路径。扩展使用共用的 TypeScript Core，可以在场景或 UI 中播放动画。[导入与播放](README.md)
