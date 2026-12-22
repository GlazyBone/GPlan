# GPlan

UE 5.5 C++ 竞技场射击项目。第一人称、第三人称和俯视角共用一套武器系统。普通射击由武器层处理，伤害、环射与闪避已接入 Gameplay Ability System（GAS）。

## 源码与试玩

**GitHub 公开版仅供阅读源码和开发文档，无法直接运行游戏。** 仓库不包含 `Content` 资源，包括关卡 `GP_TestMap`、蓝图、动画和界面。即使编译通过，也无法从公开版还原可玩场景。文档中的编辑器配置和测试记录来自包含资源的本地工程。

项目完成后会单独打包可玩版本，并在这里更新网盘下载链接。目前尚未发布试玩包。

## 开发入口

- [开发进度与下一项任务](Docs/Progress.md)
- [架构与数据流](Docs/Architecture.md) · [武器与持枪动画计划](Docs/Systems/Weapons.md)
- [GAS 实施清单](Docs/Systems/GAS.md) · [编辑器验收表](Docs/Tests/Combat.md)
- [从旧血量组件迁移到 GAS](Docs/Systems/GAS-Retrospective.md)
- [开发约定与 AI 协作](AGENTS.md)

