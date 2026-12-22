# GPlan 开发进度

## 下一步

**AI-01 · 一个远程敌人发现并追击玩家。** 先在本地测试地图放一个独立于静态 Dummy 的敌人，复用角色基类和敌人自持 ASC。由权威端 AIController 驱动，第一步只做导航、发现玩家、追到配置距离停下、玩家拉远后恢复追击，死亡或终局停止。先核对现有模块与敌人资产，提供 NavMesh、黑板和行为树配置步骤。感知距离、停止距离、移动速度留在编辑器给用户调。

随后接敌人射击、遮挡与攻击节奏，再接波次。借真实敌人补测 [GAS-06 待验项](Tests/Combat.md)，无需重做用户已验证的操作。近战冲击波、[武器与动画设计](Systems/Weapons.md)按实机需求排期。

## 最近验证 · 2026-12-22

- GAS-06 已编译 Editor / Game，自动化 8/8 通过，单机无界面验证了三视角连续战斗、闪避中途死亡、结算和重开。详见[验收表](Tests/Combat.md)和[迁移复盘](Systems/GAS-Retrospective.md)。本轮无新增蓝图配置，未运行 PIE 或联机。手感与简易动画由用户调整。

- 保留用户配置的 600 cm / 0.75 秒。无输入时第一、三人称向镜头水平后方闪避，俯视角向角色后方闪避。原项目 GPlanEditor 已编译，三项 GPlan.Dodge 及[无界面三视角后撤](Tests/Combat.md#复现记录)通过。

- 根据用户录像复现全身闪避撞飞。玩家网格改为忽略 EnemyCharacter，保留胶囊阻挡。两种视角相同输入复测均通过，详见[实测](Tests/Combat.md#复现记录)。本次未修改资产和技能数值。

- 闪避增加可编辑速度倍率曲线，动画图在左手 IK 前混合双臂，本机第一人称权重 0.35，远端保持全身。常规 GPlanEditor、19 个项目蓝图和三项 GPlan.Dodge 测试通过。[无界面测试](Tests/Combat.md#复现记录)验证了分层、速度、阻挡、掉落与死亡血条。原始收尾撞飞未稳定复现，已加物理推力和静态靶碰撞保护，待确认实际画面。低帧率下有离散位移偏差。

- 用户确认上一版切镜逻辑正常，但动作显得笨重。本轮保留动画原速，距离改为 600 cm。本机第一人称不切镜且不播闪避动作，第三人称、俯视角与远端观察者播放。闪避用 State.BlockWeaponFire 停火，环射允许连射。已编译 GPlanEditor、19 个项目蓝图，两个自动化用例通过。[单机和双进程测试记录](Tests/Combat.md#复现记录)已更新。画面与手感待 PIE。
- 联机试验中客户端预测会因权威检查失败取消闪避。改为 ServerOnly 后，本机双进程互相看到前闪动画，两端终点一致。客户端方向传输、预测、射击联机限制和延迟测试仍待联机阶段。

## 最近验证 · 2026-12-19

- GAS-05 第二轮。用户确认上一版第一人称不再卡顿，但身体遮镜。改为仅第一人称闪避临时借用第三人称镜头。450 cm 对齐四向动画原速（约 0.93–1 秒），保留垂直速度和重力。环射保持施法 1 秒，普通连射等施法结束再恢复。已编译 GPlanEditor 和 19 个项目蓝图，GPlan.Dodge 两项通过。三视角、技能交叠、无敌、跳跃曲线及空中距离偏差见[本轮实测](Tests/Combat.md#复现记录)。本轮画面待用户 PIE。

- GAS-05 调整为 450 cm / 0.5 秒，第一、三人称静止按视线水平前向，俯视角沿角色前向。第一人称闪避镜头隔离颈部位移，使用最终输出前的 FullBody 播放四向动作。环射和闪避均暂停普通射击，全部结束且按键仍按住才在 0.1 秒后恢复。常规 GPlanEditor 构建和 19 个项目蓝图编译通过，两个自动化用例通过。无界面运行结果见[实测记录](Tests/Combat.md#复现记录)。旧的两处 DefaultSlot 仍有重复警告，没拆原有两条瞄准分支。

- GAS-05 复核。按用户最新要求删除历史移动方向，静止时使用角色前向。核对本机引擎源码后，将 ConstantForce 的 Strength 从加速度公式修正为速度（距离 / 时长），补校验 Cooldown.Dodge，接入可选四向原地动作。已编译 GPlanEditor，16 个项目蓝图编译 0 错误、0 警告、0 加载失败。两项 GPlan.Dodge 自动化测试通过，范围及日志见[实测记录](Tests/Combat.md#复现记录)。未修改 Content，尚未验证实际关卡与动画播放。
- GAS-05 初版使用 CharacterMovement 的根运动任务和独立无敌 GE，任务结束速度设为零。死亡沿用基类 CancelAllAbilities，旧 Pawn 的 UnPossessed 仅按闪避技能标签取消旧 Avatar 技能，终局委托取消当前技能。初测保留普通射击和环射并行。

- 用户确认 Skydive 已完成 04B 控件配置。05 已加入 DodgeAction、共享的技能请求入口、GetDodgeDirection 和无敌效果句柄。GPlanEditor Win64 Development 构建通过，含两个新控件在内的 16 个项目蓝图编译 0 错误、0 警告、0 加载失败。日志 `W:\AI_Workspace\Codex\GPlan\Logs\GAS05-Setup-20261219-164447-{UBT,BP}.log`。闪避运行逻辑和相关资产未完成，未进行闪避 PIE。

- 04A 用户确认环射及所列边界场景 PIE 正常。04B 已接入并复核。控制器在 BeginPlay 和 PlayerState 复制到达时管理技能栏，已结算时不新建。冷却控件从所属 PlayerState 的 ASC 读取剩余时间和总时长，标签存在时复用一个 0.1 秒刷新 Timer，最后一层标签消失时停表归零，销毁时解除订阅。GPlanEditor Win64 Development 通过，14 个项目蓝图编译 0 错误、0 警告、0 加载失败。日志位于 `W:\AI_Workspace\Codex\GPlan\Logs\GAS04B-Review-20261219-154126-{UBT,BP}.log`。两个新 WBP 尚未创建，冷却显示待 PIE。

- 复核 04A 授予、输入、CommitAbility 和逐方向生成路径。遮挡使用 Visibility 射线，实际薄墙碰撞和贴墙生成待 PIE。04B 已建 GPSkillCooldownWidget 和控制器技能栏配置入口，仅骨架。已刷新 VS 工程，GPlanEditor Win64 Development 编译通过，现有 12 个项目蓝图编译 0 错误、0 警告。日志在 `W:\AI_Workspace\Codex\GPlan\Logs\GAS04B-Setup-20261219-114240-{UBT,BP}.log`。未修改 Content。

- GAS-04A 运行逻辑已接入：玩家 ASC 初始化后权威端按技能类去重授予；控制器 Started 按 `Ability.RadialBurst` 请求；技能校验当前 Avatar、武器、弹数、生成半径、死亡和 GameMode 结算状态，`CommitAbility` 成功后均匀水平发射。中心至生成点的 Visibility 检测阻止贴墙方向穿墙生成，单颗失败跳过，至少一颗成功才调用一次 `OnBurstFired`。技能结束由 GAS 清理拥有标签，冷却来自配置的 GE，未引入计时器。普通射击实现未改。`GPlanEditor Win64 Development` 编译通过。命令行检查 `Content/GPlan` 内 12 个 BP/ABP/GE/WBP 命名蓝图，0 错误、0 警告、0 加载失败；AnimBP 有跳跃动画循环设置提示。未修改 Content。D1/D2 尚未 PIE，GA、冷却 GE、IA 和按键映射待配置。

- 用户确认 GAS-03C 单机 PIE 清完敌人显示胜利面板，点击按钮和结算后按 Enter 均可重开。常规胜利路径通过，其他边界留在回归清单。
- GAS-04A 已准备 StartupAbilities、RadialBurstAction、SpawnRadius、GetBaseDamage 和 OnBurstFired。GPlanEditor Win64 Development 编译通过，12 个项目蓝图编译 0 错误、0 警告。日志在 `W:\AI_Workspace\Codex\GPlan\Logs\GAS04-Setup-20261219-095448-{UBT,BP}.log`。仅接口，技能仍会立即取消，未配置或运行环射。

## 最近验证 · 2026-12-18

- GAS-03C 修复 `HandleMatchEnded` 缺少 UFUNCTION 导致动态绑定失败的问题。已重新执行 UHT、构建 GPlanEditor，12 个蓝图编译 0 错误、0 警告。单机 `-game -nullrhi` 注入 Enter，在局中不重载，胜利与失败结算后各重载一次。日志和未测项见 [C2 记录](Tests/Combat.md#复现记录)。
- GameMode 以首个终局事件锁定状态，控制器通过 OnMatchEnded 接收最终击杀数。按钮和 IA_Restart 共用单机重开入口。当前 Enter 是结算后测试快捷键，未实现局中暂停菜单。

- GAS-03C 新增 `UI/GPMatchResultWidget`，包含胜负与击杀文字、按钮重开请求。VS 工程已刷新，GPlanEditor Win64 Development 编译成功，现有 11 个蓝图编译 0 错误、0 警告。日志位于 `W:\AI_Workspace\Codex\GPlan\Logs\GAS03C-Widget-20261218-184020-{UBT,BP}.log`。尚无结算蓝图和完整对局验证。
- GAS-03B 两个血条已配置，用户确认敌人血条 PIE 正常。单机无界面运行读回玩家血条进度、数字、换 Pawn 后的目标及五个 Dummy 的独立百分比，详见 [C1 记录](Tests/Combat.md#复现记录)。未做玩家 HUD 的画面检查。
- GAS-03A 已复核编译，单机无界面验证敌方弹丸扣血、死亡停火、移动禁用、切换视角、同 Pawn 重绑和新 Pawn 满血可开火。[测试记录](Tests/Combat.md#复现记录)区分用户 PIE 与无界面结果。用户确认 GAS-02 编辑器射击正常，已核对 GE 和两个弹丸的资产配置。
- [多 Agent 协作工具需求](GPlanDevTools.md) 单独保存，未开发或启用。当前仍实行同工作区单窗口写入。
- GAS-03A 玩家死亡逻辑：玩家通过现有 `Data.Damage → UGPAttributeSet::PostGameplayEffectExecute → AGPCharacterBase::HandleDeath` 入口死亡。基类取消活动技能并标记 `State.Dead`，玩家覆写死亡表现停止普通射击、瞄准和移动；玩家控制器拒绝死亡后的移动/跳跃，玩家与武器组件入口也拒绝新的开火。未禁用整个控制器输入，相机视角和视角切换保留。PlayerState 记录死亡 Pawn，在权威端真正换成新 Pawn 时取消技能、清除持续效果与死亡标签并恢复 HP；同 Pawn 重复初始化不会回血。`GPlanEditor Win64 Development` 在允许 UBT 创建本地构建会话目录后完整成功。未修改 Content。后续无界面实测见验收表，完整 PIE 待验。

- GAS-02 代码接入：武器新增可复用的指定位置/方向弹丸生成入口，使用延迟生成并在 BeginPlay 前注入伤害；普通开火保留原表现调用侧。弹丸仅在权威端通过发射 ASC 构建带攻击 Pawn Instigator、弹丸 EffectCauser/SourceObject 与 HitResult 的 EffectContext，以 `Data.Damage` SetByCaller 应用配置 GE 到目标 ASC，不再调用 `ApplyDamage`。无目标 ASC 的场景碰撞静默销毁；目标 GAS ASC 存在时，缺少 Source ASC、GE 或 Spec 才记录 Warning。Dummy 不再订阅旧血量死亡委托，改在基类 `OnDeathStarted` 处理死亡表现并由权威端通知 GameMode。旧 HealthComponent 子对象暂保留以兼容蓝图，但关闭其旧 AnyDamage 扣血入口。MaxHP base/current 修改分别在 `PreAttributeBaseChange`、`PreAttributeChange` 限制至少为 1，`PostAttributeChange` 只在 MaxHP 下降且 HP 超限时收敛，不自动回血。本轮修正后的 `GPlanEditor Win64 Development` 编译通过；之后的蓝图配置和运行结果见上方复测记录。

- A2 开火换人修复：玩家 `UnPossessed` 先调用 `StopWeaponFire()` 清除角色开火标记和武器循环 Timer，再清除瞄准状态，最后执行父类解绑及 ASC 清理。`GPlanEditor Win64 Development` 编译通过。指定脚本 `Test-GAS01FireSwap.ps1` 通过，六次采样为 `1,0,1,0,0,0`，确认正常松开和 Pawn 切换都停止旧武器 Timer。日志：`W:\AI_Workspace\Codex\GPlan\Logs\GAS01-FireSwap-20261218-105458.log`。用户现已确认 GAS-01 编辑器回归正常，未提供额外运行细节；网络验证仍未执行。
- UE 5.5.4 Win64 Development 的 Editor、Game 构建通过，GPlan 的 8 个蓝图编译通过。GP_TestMap 无界面单机验证了 A1 和 A2 的引用清理部分。另测按住开火时切换角色，旧枪 Timer 残留，重复两次均失败。尚未进行本轮 PIE、联网、实际手感与击杀验收。
- 下面为先前各轮记录，状态以上述复测结果为准。

- 2026-12-18 针对 GAS-01 Pawn 切换缺陷修正 ASC 生命周期：玩家 UnPossess 及客户端 PlayerState 为空/变化时解绑属性委托并清除外部 ASC/属性集缓存；ActorInfo 仅在 ASC 当前 Avatar 仍为本 Pawn 时清理。Dummy 的自有默认子对象引用在清理阶段保留。初始化日志现在读取 ASC 实际 Owner/Avatar。`GPlanEditor Win64 Development` 编译通过；尚未执行 UE 编辑器双 Pawn 切换 PIE 复测。
- 本次完成 GAS-01 代码接入：`AGPGameMode` 默认使用 `AGPPlayerState`；玩家与 Dummy 改继承 `AGPCharacterBase`；玩家在 `PossessedBy` / `OnRep_PlayerState` 连接 PlayerState ASC，Dummy 在 `BeginPlay` 连接自有 ASC。基类负责重复安全初始化、HP 属性回调订阅及 Pawn 解绑/销毁清理。Dummy 旧 `HealthComponent` 仍是唯一扣血路径。`GPlanEditor Win64 Development` 编译通过。尚未在 UE 编辑器重编蓝图或运行 PIE。
- 在原有工作区上编译 `GPlanEditor Win64 Development` 通过。已有 `GPPlayerState`、`GPCharacterBase`、`GPAttributeSet`、`GPGameplayTags` 的头文件和实现共八份，接手时尚未提交，切勿用 HEAD 覆盖。
- 新增 `GPGA_RadialBurst` 与 `GPGA_Dodge` 抽象技能骨架后，UHT、`GPlanEditor` 和 `GPlan` 的 Win64 Development 构建均通过。已刷新 VS 2022 工程。没有修改蓝图、资产和输入映射。
- 使用 UE 5.5.4 命令行限定检查 `/Game/GPlan` 的 8 个蓝图，8 个均成功编译，0 错误、0 警告、0 加载失败。复查方法见[蓝图检查](Tests/Combat.md#蓝图检查)。
- 打包前另查第三方 `QuangPhan/G2_Mercenaries` 下 `BP_CharacterSeparate_Master`、`BP_Combine_Master` 的 `ResetOrientationAndPosition` 节点错误。首次筛选参数失效时发现，未改素材。需核实目标地图是否引用它们。

## 当前阶段汇总

| 任务 | 代码进度 | 验收 |
|---|---|---|
| [GAS-01](Systems/GAS.md#gas-01) 角色初始化 | ASC 清理与开火换人脚本复测通过，用户确认编辑器回归正常 | 网络验证未执行 |
| [GAS-02](Systems/GAS.md#gas-02) 一颗子弹 | 代码和蓝图已配置，用户确认 PIE 基础射击正常 | B1 无界面通过，B2–B4 剩余边界见验收表 |
| [GAS-03](Systems/GAS.md#gas-03) 血条、死亡与重开 | 03A–03C 已接入，结算委托已修复 | 胜利画面、按钮与 Enter 重开已通过 PIE，其余见 C1、C2 |
| [GAS-04](Systems/GAS.md#gas-04) 环射 | 04A、04B 已配置并编译 | 用户确认双技能冷却显示正常，停火和恢复已有无界面验证 |
| [GAS-05](Systems/GAS.md#gas-05) 闪避 | 本机第一人称双臂，其他视角全身，闪避时停火 | 用户确认撞飞已修复，保留 0.75 秒。已验死亡打断，换人与独立无敌 GE 待验 |
| [GAS-06](Systems/GAS.md#gas-06) 回归 | 双目标编译通过，[迁移复盘](Systems/GAS-Retrospective.md)已写 | 8 项自动化和单机组合通过，[余项](Tests/Combat.md)随 AI 接入补测 |

更新本页时保留当前入口、最近一次验证、未完成项和下一步。用例结果写在验收表，避免复制整个构建日志或聊天记录。

## GAS-02 与 GAS-03A 复测入口

- `GE_Damage` 已确认 Instant，Modifier 为 GPAttributeSet.Damage、Add、SetByCaller（Data.Damage）。两个弹丸蓝图均已引用，BP_TestRifle 默认伤害 25。不要重复创建。
- `GP_TestMap` 的 Dummy 暂无自动射击逻辑。无界面测试在游戏进程中临时生成第二把步枪，指定 Dummy 为 Owner 并使用 BP_EnemyProjectile，调用 SpawnProjectileAt 朝玩家发射。没有修改地图。03B 测试沿用这个入口或临时 PIE 测试发射器，验收玩家血条及受伤后才绑定的情况。
- 待补测瞄准解除、三视角操作、活动技能及效果清理。换 Pawn 和整局重开分别记录。


## 求职版本计划

按每周约 3 个开发日、8 周约 24 个开发日估算。沿用原六阶段方案的技术方向，按可玩版本安排顺序。周数从本次启动算起，属于计划。

| 时间 | 交付目标 |
|---|---|
| 第 1 周 | 冻结三视角基础操作，普通子弹经 GAS 扣血、死亡、计数，血条可观察 |
| 第 2 周 | 环射和闪避，含冷却、无敌、回归和一页迁移说明 |
| 第 3–4 周 | 一个远程 AI 主体和数据变体，配置三波竞技场，能胜利、失败、重开 |
| 第 5 周 | 接入 ESC 暂停、主菜单与共用基础设置页，稳定单机包、录制素材、补测。按实际可玩的功能开始试投 |
| 第 6–7 周 | 优先验证 Listen Server 加一名客户端的开火、伤害、死亡、胜负；记录性能数据和优化对比 |
| 第 8 周 | 独立环境验证、视频、README、简历、面试复盘 |

若时间不足，保留已验证的单机版本。第二把枪、简化成长按余量安排。完整背包与掉落、额外 AoE、大规模 Horde 和扩展联机继续留在后续计划。
