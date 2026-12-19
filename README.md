# GPlan

UE 5.5 C++ 竞技场射击项目。第一人称、第三人称和俯视角共用一套武器系统。当前正在把基础射击迁移到 Gameplay Ability System（GAS）。

## 开发入口

- [开发进度与下一项任务](Docs/Progress.md)
- [架构与数据流](Docs/Architecture.md)
- [GAS 实施清单](Docs/Systems/GAS.md) · [编辑器验收表](Docs/Tests/Combat.md)
- [开发约定与 AI 协作](AGENTS.md)

## 本机运行

使用 UE 5.5 和 Visual Studio 2022。首次检出时从 `GPlan.uproject` 生成 VS 工程，编译 `Development Editor | Win64`，再打开项目中的 `/Game/GPlan/Maps/GP_TestMap`。修改反射声明或继承关系时关闭编辑器，从项目根目录执行常规构建。以下命令使用当前开发机的引擎位置。

```powershell
$project = (Resolve-Path -LiteralPath '.\GPlan.uproject').Path
& 'W:\UE5\UE_5.5\Engine\Build\BatchFiles\Build.bat' GPlanEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
```

将目标换为 `GPlan` 可检查游戏目标编译。可分发版本还需单独完成资源烘焙、打包和运行验证。

