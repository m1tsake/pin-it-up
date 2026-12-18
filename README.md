# Pin it up

右键点击 Windows 窗口的标题栏，选「置顶」，就能让它留在其他普通窗口上方。再点一次即可取消。

**[下载 1.1.1 便携版](https://github.com/m1tsake/pin-it-up/releases/download/v1.1.1/Pin-it-up-1.1.1-win-x64.zip)** · [查看发布说明](https://github.com/m1tsake/pin-it-up/releases/latest)

适用于 Windows 10 / 11 x64，支持 32 位和 64 位桌面应用。免安装，不联网，不占用快捷键。

## 使用方法

完整解压后，双击 `Pin it up.exe`。程序没有主窗口，任务栏通知区域会出现一枚蓝底白色的图钉。

- **标题栏右键菜单里没有「置顶」？** 右键点击托盘图钉，打开「选择窗口置顶」，再点窗口名称。同名窗口会标出编号和尺寸，已置顶的窗口前会显示 ✓。
- **想同时置顶几个窗口？** 逐个勾选即可。它们之间的前后顺序由 Windows 管理。
- **想一次恢复所有改动？** 在托盘菜单中选「撤销本次置顶操作」。选「退出」也会恢复本次改动，并关闭工具。

重新打开的窗口不会继承之前的设置。升级或删除前，请先从托盘退出。强制结束进程可能让窗口保持置顶，关闭并重新打开该窗口即可。

## 兼容性

请保留主程序旁的 `support` 文件夹。工具通过 Windows 消息钩子为标准系统菜单添加「置顶」，其中两个 DLL 分别支持 32 位和 64 位窗口。32 位辅助进程会随主程序退出。

如果目标应用以管理员身份运行，工具也需要相同权限。部分受保护的窗口可能无法操作。

## 构建与测试

在 Windows 上安装 MinGW-w64，确保工具链包含 GCC、dlltool 和 windres，并支持生成 32 位代码。仓库已包含图标，只有重新生成图标时才需要 Python 和 Pillow。

在仓库根目录打开 PowerShell。脚本默认从 `C:\mingw64\bin` 查找工具，也可用 `-CompilerBin` 指定路径。

```powershell
.\build.ps1
.\test-picker.ps1
.\test.ps1
```

构建结果位于仓库同级的 `Pin it up-build` 目录。第二条命令测试托盘窗口列表，第三条命令启动工具，分别用 64 位和 32 位测试窗口验证菜单、置顶顺序和退出恢复。运行集成测试前请先退出已有实例。

便携包还包含使用说明和 [第三方运行库许可文件](licenses/)。

## 许可

Copyright (C) 2026 m1tsake

Pin it up 的原创代码、脚本、图标和文档采用 [GNU GPL 第 3 版](LICENSE)（GPL-3.0-only）。你可以使用、修改和再分发本项目。分发程序时，请按 GPL 第 3 版的要求提供对应源码并保留许可声明。本项目不提供担保。

第三方组件沿用各自的许可。便携包保留了 [MinGW-w64 运行库声明](licenses/MinGW-w64-runtime.txt) 和 [GCC 运行库例外条款 3.1](licenses/GCC-runtime-exception.txt)。[Pillow](https://pillow.readthedocs.io/en/stable/about.html#license) 仅用于绘制图标，不随程序分发。
