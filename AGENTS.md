# GPlan — Agent 速查

## 从哪开始
- 本机文件存放：Codex 自行生成的临时脚本、中间资料、下载、导出和可指定位置的日志放到 `W:\AI_Workspace\Codex\GPlan\` 下，按需建子目录。可控的临时目录只对当前命令设置。项目源码、正式文档和资产留在仓库；UE、系统及工具要求的构建目录和缓存遵循其约束。不要改全局环境变量或自动迁移旧文件。
- 先读 [当前进度](Docs/Progress.md) 的“下一步”，用 `git status --short` 区分已有改动与本次任务。只读相关源码、[架构](Docs/Architecture.md) 对应小节和[阶段二任务](Docs/Systems/GAS.md) 中指定编号。无需重读外部旧方案、整个 Content 或构建产物。
- 规划窗口负责方案、类骨架与验收条件，实施窗口按任务编号接手。一次只让一个窗口写同一工作区。用户只讨论方案时不改文件，明确要求实现时直接建类、修改、编译和检查。
- 一次完成一个可验证行为，保留用户在工作区的实现。不顺手重构相机、动画或其他系统。用户未要求时不提交、不回退、不覆盖现有改动。
- 完成后更新进度中的证据和下一步。交接时简述调用链、关键选择、编译结果、具体蓝图配置和复测步骤。分别标明“已编译”“待配置”“PIE 已验证”。从未运行过的行为不能标为通过。

## 跨会话开发规则
- 用户负责手感、简单动画编辑和 Git。开发在完整 GPlan 工作区进行。用户先提交代码和文档，通过工具同步到 GPlan-Public，再单独提交 Content。不要同时修改两个工作树。公开版无资产，README 不提供直接运行步骤。
- 新增可调手感参数时，优先复用已有蓝图默认值、曲线或 GE。新参数用 EditDefaultsOnly 等合适入口，注明单位和合法范围。交接给出资产、字段路径、当前值与联动项。保留用户已调数值，除非另有要求，只验证功能和边界，不反复代调手感。
- 加判断前先看调用点、当前函数和被调接口。对同一同步路径上已保证且未失效的条件，只在负责该约束的入口校验一次。私有辅助函数注明前置条件。不要沿调用链复制判空、限幅或权限判断。
- 独立入口、服务端接收外部数据、Timer、异步回调、委托广播或蓝图可能改变对象状态时，重新确认相关条件。保留 UE 生命周期和权威边界检查。不要为去重全局删除保护或引入通用包装层。
- 绑定动态委托先核对 UFUNCTION 和签名，再核对重复绑定及解绑时机。变更涉及反射时完整编译并触发一次真实回调。重复故障优先补系统验收用例或自动化测试，不逐类复制规则文档。

## 构建与运行
- **引擎**：Unreal Engine 5.5（`.uproject` 中 `"EngineAssociation": "5.5"`）
- **打开编辑器**：双击 `GPlan.uproject`
- **IDE 编译**：打开 `GPlan.sln` → 编译 `GPlan`（Game）或 `GPlanEditor`（Editor）
- **Live Coding**：可用（见 `.cursor/rules/unreal-live-coding.mdc`）；增删 `UPROPERTY` / `UFUNCTION` / `UCLASS` 等反射项需完整编译

## 模块结构
- 单一 Runtime 模块 `Source/GPlan/`，按 `Framework/`、`Characters/`、`Combat/`、`AbilitySystem/` 分目录，无 `Public/`、`Private/` 拆分
- Target：`GPlan.Target.cs`（Game）、`GPlanEditor.Target.cs`（Editor）；`BuildSettingsVersion.V5`，`IncludeOrderVersion.Unreal5_5`
- `PCHUsage = UseExplicitOrSharedPCHs`
- 当前 Public 依赖见 [GPlan.Build.cs](Source/GPlan/GPlan.Build.cs)，含 `Core`、`CoreUObject`、`Engine`、`InputCore`、`EnhancedInput`、`Niagara`、`GameplayAbilities`、`GameplayTags`、`GameplayTasks`
- `.uproject` 已启用插件：`GameplayAbilities`、`ModelingToolsEditorMode`（仅 Editor）
- 模块根目录已加入 include 路径，跨目录用 `"Characters/GPCharacterBase.h"` 这样的相对路径。

## 核心约定（详见 `.cursor/rules/project-conventions.mdc`）
| 项 | 约定 |
|------|------|
| **类型前缀** | `GP` + UE 前缀 → `AGPPlayerCharacter`、`UGPHealthComponent` |
| **文件名** | 与主类同名（`GPHealthComponent.h/.cpp`） |
| **API 宏** | 跨模块导出的 `UCLASS` 使用 `GPLAN_API` |
| **bool** | `b` 前缀（`bIsDead`） |
| **输入回调** | `Input_` 前缀（`Input_Move`、`Input_Jump`） |
| **动态委托** | 新类型用 `FOn…Sign`。保留已有 `FOnCharacterHPChanged`、`FOnDeath` 等名称和蓝图绑定 |
| **UPROPERTY Category** | 简短英文（`Camera`、`Input`、`HP`、`Bullet`） |
| **日志** | 仅用 `LogGP`（`UE_LOG(LogGP, Display, ...)`） |

## C++ / UE 习惯
- Header：`#pragma once` → 必要 include → `*.generated.h`（最后一个 include）→ 前向声明 → 类型定义
- 实现文件先 include 对应 `.h`；构造函数用 `CreateDefaultSubobject` + `SetupAttachment`
- 子对象：`VisibleAnywhere, BlueprintReadOnly` + `meta=(AllowPrivateAccess="true")`（私有/受限成员）
- 可调数值：`EditDefaultsOnly`；只读状态：`VisibleAnywhere` + `BlueprintReadOnly`
- 不需要每帧逻辑时关 Tick（组件：`PrimaryComponentTick.bCanEverTick = false`）
- Override 先 `Super::`；指针判空；数值做边界保护（如血量不为负）
- 对外事件：`DECLARE_DYNAMIC_MULTICAST_DELEGATE_*` + `BlueprintAssignable`
- 网格 / 动画蓝图等资产在 Blueprint 指定，C++ 不硬编码 `/Game/...` 路径

### 沿用现有源码风格
- 新 C++ 文件保留项目版权头，按 `.editorconfig` 用 UTF-8 BOM、CRLF。函数和多行分支的大括号另起一行，缩进跟随相邻代码。短保护分支可写 `if (!Actor) { return; }`。
- 按输入资产、组件、可调参数、运行时状态、回调分组。用中文 `/** ... */` 说明属性用途、单位和接口约束，用 `//` 解释特殊分支的原因，例如俯视角贴身瞄准的回退条件。
- 反射对象成员用 `UPROPERTY` 配合 `TObjectPtr`，可配置类用 `TSubclassOf`。只读查询加 `const`，小型 getter 可内联。布尔查询可用 `IsAiming()`，输入/输出参数沿用 `InDamage`、`OutAimPoint`。
- 可调值就地初始化，按需加 `ClampMin` 等编辑器限制，运行时再用 `FMath` 检查范围。周期逻辑优先沿用 Timer，停火、死亡、退出时清理。持续按键覆盖松开与取消。
- 事件先更新状态再广播，重复绑定、重复死亡要防重。日志带 `GetNameSafe`、伤害来源或数值，避免逐帧输出。保留现有蓝图可见名称、挂点和默认子对象名称。

## 架构职责
- `AGPGameMode`：模式入口
- `AGPPlayerCharacter`：Pawn / 相机 / 移动（**不**绑主输入）
- `AGPPlayerController`：Enhanced Input 绑定与 `Input_*` 回调
- `AGPWeaponBase` / `UGPWeaponComponent`：武器开火与持有。普通射击留在武器层
- `AGPProjectile`：命中和投递伤害。`UGPHealthComponent` 是迁移前 Dummy 的旧血量路径
- GAS 目标：玩家由 `AGPPlayerState` 持有 ASC，敌人自持。沿用 `UGPAttributeSet`，伤害经 `Data.Damage` 结算；`AGPCharacterBase` 负责死亡。一个目标只允许一条扣血路径

## 新增依赖
1. 改 `Source/GPlan/GPlan.Build.cs`（`PublicDependencyModuleNames` / `PrivateDependencyModuleNames`）
2. 若是插件，同步写入 `GPlan.uproject` → `Plugins`
3. 重新生成工程文件（右键 `.uproject` → Generate Visual Studio project files）

## 禁止事项
- 不要改用非 `GP` 的项目类型前缀，或拆散 `GPXxx` 文件命名
- 不要在 Character 上新增主输入绑定（应扩展 `AGPPlayerController`）
- 不要无必要开 Tick；不要省略 `Super::`；不要跳过空指针检查
- 不要在 C++ 中大面积硬编码 Content 路径；不要引入未写入 `Build.cs` 的模块
- 不要擅自新增平行日志类别替代 `LogGP`；不要提交无关格式化或与任务无关的改动

## Git Ignore（摘要）
- 忽略：`Binaries/`、`Intermediate/`、`Saved/`、`DerivedDataCache/`、`Build/`、`.vs/`、`*.sln`、`*.suo`、`*.pch`、`*.dll`、`*.exe`
- 纳入版本控制：`Source/`、`Content/`、`Config/`、`.uproject` 及 `Source` 下的 `.Build.cs` / `.Target.cs`

## 相关文件
- `.cursor/rules/project-conventions.mdc` — 本项目约定（优先遵循）
- `.cursor/rules/unreal-conventions.mdc` — 通用 UE 命名与风格
- `.cursor/rules/unreal-build-system.mdc` — 通用 Build.cs / Target.cs 说明（其中 Public/Private 拆分、`V4` 示例**不适用于**本仓库；以本文件与 `project-conventions.mdc` 为准）
- `Config/DefaultEngine.ini`、`DefaultGame.ini`、`DefaultInput.ini` — 项目配置
