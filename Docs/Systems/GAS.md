# 阶段二 · GAS 实施清单

每个编号对应一次能独立检查的改动。按 [进度](../Progress.md) 选择编号，只读取对应小节和有关源码。所有路径相对 `Source/GPlan/`。GAS-01 至 05 保留分步实施时的要求，早期过渡方案不要重复实现。实际完成情况以进度和[验收表](../Tests/Combat.md)为准。

## GAS-01

**让玩家和 Dummy 都能找到正确的 ASC。** 本次保留原射击、伤害、死亡、相机与输入。暂不授予技能。

- [ ] `Framework/GPGameMode` 默认使用 `AGPPlayerState`。核对实际地图 GameMode 覆盖和蓝图 Player State Class。`GPPlayerState` 已创建 ASC 与属性集，直接用 getter。
- [ ] `Characters/GPPlayerCharacter` 和 `GPEnemyDummy` 改继承 `AGPCharacterBase`。保留当前构造、Tick 配置、组件名和现有蓝图接口。先核对同名属性及委托，避免反射冲突。
- [ ] 玩家在 `PossessedBy` 与 `OnRep_PlayerState` 调用父类后走同一初始化函数。从 PlayerState 取 ASC 和属性集，调用 `InitAbilityActorInfo(PlayerState, this)`。PlayerState 尚未就绪时安全返回。
- [ ] Dummy 在构造时填充基类已有的 ASC/属性集指针，创建敌人自己的默认子对象。`BeginPlay` 调用 `InitAbilityActorInfo(this, this)`。先保留旧组件作为唯一扣血者，不将 GAS HP 绑定到正式 UI。
- [ ] `GPCharacterBase` 在 ActorInfo 就绪后调用 `BindAttributeCallbacks`。现有布尔标记只防重复，换 ASC、解绑角色或销毁时还要释放旧订阅。旧 Pawn 不能清掉新 Pawn 的 Avatar。重复回调不能重置 HP。
- [ ] 用 `LogGP` 在初始化完成时打印 Owner、Avatar、HP/MaxHP，便于核对。初值沿用属性集的 100/100。不同初始数值确有需求时再加初始化 GE，仅权威端每次新生命应用一次。

**编辑器**　重开并编译 `BP_GPGameMode`、`BP_GPPlayerCharacter`、`BP_EnemyDummy`。检查 `GP_TestMap` 的 World Settings 和运行中的 PlayerState 实例。全局配置目前引用旧重定向路径，核对实际生效的 `/Game/GPlan/Core/BP_GPGameMode`，不批量修复资产。

**完成依据**　A1、A2。解释玩家为何选择 PlayerState 作为 Owner、角色作为 Avatar。

## GAS-02

**打通第一发普通子弹到击杀统计。** 在一次改动中切换旧伤害和 Dummy 的死亡处理。

- [ ] `Combat/GPWeaponBase` 和 `GPProjectile` 保留 Owner 为武器、Instigator 为发射 Pawn。提取按位置、方向、伤害生成单颗弹丸的入口，返回生成结果。把开火表现留在调用侧。若初始化依赖 BeginPlay 前数据，使用延迟生成，在 FinishSpawning 前注入。
- [ ] `GPProjectile::OnHit` 只在权威端结算一次。过滤自身、武器、发射者、友方和无效目标。碰墙正常销毁，无目标 ASC 或 GE 配置失败时不补走旧扣血。区分可忽略碰撞与确实消耗子弹的命中。
- [ ] 用发射者 ASC 构建 EffectContext 与 Spec，保留来源、投射物和 HitResult。`Data.Damage` 传正伤害，由目标 ASC 应用。复用 `GPGameplayTags::Data_Damage`，不再创建另一套标签。
- [ ] `AbilitySystem/GPAttributeSet` 沿用既有 Damage 清零、无敌、死亡与 Clamp。补查 MaxHP 下降后 HP 越界、重复致死、伤害来源。不要在武器或 UI 再次扣血。
- [ ] `Characters/GPEnemyDummy` 停用旧 HealthComponent 和死亡订阅。迁移 `EnemyDead` 行为到 `OnDeathStarted`，保留父类处理、停移动、关碰撞、死亡动画和延迟销毁。权威端只通知 `AGPGameMode` 一次。核对蓝图引用后再移除不再使用的旧组件，不批量删除资源。

**编辑器**　建立 `GE_Damage`（Instant，Modifier 属性 `GPAttributeSet.Damage`，Add，Set By Caller，Data Tag 选 `Data.Damage`）。在投射物默认值配置 GE，检查 `BP_PlayerProjectile` 和 `BP_EnemyProjectile` 碰撞通道。`BP_TestRifle` 测试伤害设 25。检查 Dummy 蓝图有无旧死亡绑定。

**完成依据**　B1–B4。能追踪一颗子弹的来源、目标、伤害和最后一次死亡通知。

## GAS-03

**让玩家受伤、死亡和 UI 统一读取 GAS。**

- [ ] `GPCharacterBase`、`GPPlayerCharacter` 和 `GPWeaponComponent` 处理死亡中止持续射击、技能和移动。已死亡时拒绝新战斗输入，保留重开入口。根据 `bIsDead` 的复制更新表现，避免网络端重复上报。
- [ ] `GPPlayerState` 上的 ASC 跨 Pawn 存活时，清理上一次生命留下的死亡标签、活动效果和旧绑定。确认新生命初始化成功，避免普通重新绑定时回血。
- [ ] 玩家与敌人血条在绑定时读取 `GetHP/GetMaxHP`，随后监听 `OnHPChanged`。蓝图销毁或更换目标时解除订阅，避免重复回调。血条比例做好零分母保护。
- [ ] 先用敌方投射物或测试发射器验证玩家受伤。检查胜利、失败和重开不会重复触发，保持三视角操作正常。

**编辑器**　给出实际 Widget、绑定对象、节点和重开路径。资产尚未创建时明确列为待配置。**完成依据**　C1、C2。

### GAS-03B

**只交付玩家与 Dummy 共用的事件驱动血条。** 03A 已提供死亡处理。结算与重开单列为 03C。本次复用 [GPHealthBarWidget](../../Source/GPlan/UI/GPHealthBarWidget.h) 和现有 UMG 依赖。

1. 完成 `SetTargetCharacter` 的 TODO。先解绑旧角色，再唯一绑定新目标的 `OnHPChanged`，首帧主动读 `GetHP/GetMaxHP`。回调签名与动态委托一致。空目标和已销毁的目标要清空或隐藏。角色属性准备好后再刷新，不能把占有 Pawn 当作 ASC 一定已就绪的信号。
2. 处理构造前传入目标、重复设置同一目标、换 Pawn、移出视口、重新构造和目标销毁。只解绑本实例的委托。比例统一在 C++ 计算。禁止 Tick 和蓝图每帧属性绑定。
3. 本地 `AGPPlayerController` 创建并复用一份玩家血条，提供可配置的 Widget 类。首次进入和更换 Pawn 都要指向正确角色。核对初次接管、已有 Pawn 和换人两种时序。保持输入模式、三视角与跨 Pawn 的 HP 语义。
4. Dummy 用屏幕空间的 `UWidgetComponent` 显示自己的血条，关闭组件碰撞，公开偏移和 Widget 类配置。确保该实例指向所属 Dummy，死亡时隐藏。不要从敌人血条查询玩家 Pawn。专用服务器不创建本地界面。
5. 用户负责编辑器资产。交接时列出 `WBP_PlayerHealthBar` 和 `WBP_EnemyHealthBar` 的父类 `GPHealthBarWidget`、进度条控件、`Event On Health Updated → Set Percent`、控制器和 Dummy 的默认值。C++ 不写死资产路径，不修改 Content。

**完成依据**　编译 Editor。按 [C1](../Tests/Combat.md) 验证半血时才创建血条、不同靶子独立变化、死亡隐藏、重复切换同一控件只刷新一次、旧目标变化不影响新目标。没有真实运行的 UI 步骤保留待测。更新进度和测试表，不修改协作工具或提交 Git。

### GAS-03C

**单机目标**　清除最后一只靶子或玩家死亡后只结算一次。显示胜负和最终击杀数，按钮或按键可以重开当前地图。沿用 [结算控件](../../Source/GPlan/UI/GPMatchResultWidget.h)，本轮不做波次、联网结算或技能授予。

#### 实施窗口 TODO

1. **GameMode 决定结果。** 现有 `NotifyEnemyKilled` 每次先加计数，`bGameWon` 只挡重复胜利。收敛为进行中、胜利、失败三个互斥状态，共用一个结束入口。仅权威端处理，默认首个有效终局事件生效。先写状态和最终击杀数再通知，结束后忽略后续击杀和失败请求。保留 `KillsToWin`、`GetEnemiesKilled`、`OnGameWon` 及现有日志兼容，胜利只广播一次，面板只监听一个统一结果来源。
2. **玩家死亡上报。** 从玩家的 `OnDeathStarted` 权威路径报告失败，保留父类和原有停火、清瞄准、停移动。仅当前玩家 Pawn 的死亡有效，Dummy 死亡、换 Pawn、退出地图和客户端 OnRep 不触发失败。不要在 AttributeSet 中判胜负。
3. **控制器处理表现。** 本地 `AGPPlayerController` 在 UI 分类增加可配置的 `MatchResultWidgetClass`。结果到达时只创建一份面板，调用 `SetResult(bWon, FinalKills)`，绑定 `OnRestartRequested`。清理结果、面板和旧血条委托，妥善处理 EndPlay。不要同时在蓝图和 C++ 中创建面板。未配置面板时仅给出可定位的告警，仍能通过重开输入恢复。
4. **结算时收住输入。** 胜利和失败都停止持续开火、瞄准与移动，拦截新的战斗输入。结算界面显示光标，避免相机切换覆盖输入模式。保留 UI 点击与重开键通路，勿全局禁用输入。不能因遗留弹丸或同帧第二个通知覆盖首个结算结果。
5. **重开整局。** 按钮和 Enhanced Input 的 `IA_Restart`（Started）走控制器同一个请求函数。只允许单机、已结算且未在重开中时触发。按当前地图重载，正确处理 PIE 前缀，不硬编码测试地图。重开后恢复正常相机对应的光标与输入模式。不依赖重新接管 Pawn 重置关卡。
6. 编译 `GPlanEditor`，先用现有测试入口验证胜负互斥及计数。按 [C2](../Tests/Combat.md) 更新实测证据、进度和蓝图配置。未配置资产、未实际运行的项分开写。保留工作区现有修改，不写 Content、不提交 Git。

#### 编辑器配置

- 在 `Content/GPlan/UI` 创建以 `GPMatchResultWidget` 为父类的 `WBP_MatchResult`。使用普通 Text Block 两个，分别命名为 `TXT_Result`、`TXT_Kills`。一个 Button 命名为 `BTN_Restart`，按钮内放显示“再来一局”的 Text Block。三个绑定控件勾选 Is Variable，名称和类型必须匹配。C++ 已负责填文字和绑定按钮，Graph 留空。
- 控制器接入后，在 `BP_GPPlayerController` 类默认值设置 `Match Result Widget Class`。创建数字布尔型 `IA_Restart`，在 `IMC_Default` 中选择未占用的按键（建议 Enter），关联控制器的重开 Action。现有视角和开火映射保持不变。

## GAS-04

**授予技能并完成一轮环射。** 入口见 [GPGA_RadialBurst.cpp](../../Source/GPlan/AbilitySystem/GPGA_RadialBurst.cpp)。

### GAS-04A · 单机环射、授予和冷却

已有配置入口，实施窗口完成以下运行逻辑。本次不改 Content，不实现菜单、闪避或冷却控件。

- [x] `AGPPlayerCharacter` 在 PlayerState 的 ASC 初始化且 Avatar 为当前角色后，仅权威端遍历 `StartupAbilities`。跳过空项和抽象类，按 ASC 已有技能类去重。重复初始化、换同类 Pawn 后每类仍只有一个 Spec，激活时读取当前 Avatar，不缓存旧 Pawn。
- [x] 在 `AGPPlayerController` 绑定 `RadialBurstAction` 的 Started，按 `Ability.RadialBurst` 请求激活。无 Pawn、死亡、结算或重开中不请求。保留松键和取消处理，不动普通射击。
- [x] 复用骨架的 `SetAssetTags`、`State.Dead` 阻止条件及 `State.RadialBursting`。校验 Avatar、武器、生成参数与弹数。提交成功才执行。蓝图只配数据与表现。
- [x] 权威端获取当前武器，在水平面均匀计算方向，沿 `SpawnRadius` 偏移并检查中心到生成点的遮挡。复用 `GetBaseDamage()`、`SpawnProjectileAt` 和 GAS-02 伤害 GE。跳过单颗生成失败。至少成功一颗才调用一次 `OnBurstFired`。
- [x] 出弹成功后用 WaitDelay 保留 State.RadialBursting，Cast Duration 默认 1 秒。环射不授予 State.BlockWeaponFire，允许施法期间持续开火、松手或重新开火。失败或取消时清理技能。冷却交给 CommitAbility 和冷却 GE。普通武器音效与技能表现各自独立。

**04A 编辑器配置（UE 5.5）**

1. 在 GE_Damage 同目录新建 GameplayEffect 子类 `GE_Cooldown_RadialBurst`。Duration Policy 选 Has Duration，Duration Magnitude 使用 Scalable Float，初测 3 秒。Components 添加 Grant Tags to Target Actor，在 Add Tags 的 Added 中选 `Cooldown.RadialBurst`。不要放在 Asset Tags，也不加 Damage 修改器。
2. 创建继承 `GPGA_RadialBurst` 的蓝图 `GA_RadialBurst`。指定 Cooldown Gameplay Effect Class，弹数先设 4，生成半径保留 60 cm。不要另外实现 Activate Ability。可选在 OnBurstFired 接一次表现。
3. 在 `BP_GPPlayerCharacter` 类默认值 Startup Abilities 加入该 GA。新建布尔型 `IA_RadialBurst`，在 `IMC_Default` 选空闲按键并在 `BP_GPPlayerController` 类默认值 Radial Burst Action 指定 IA。
4. 先验 D1 和 D2 的实际冷却与连射。按一次出一轮，按住不重复，3 秒内重新按无效。改为 24 发后测贴墙及连射。没有面板也能测冷却。

### GAS-04B · 冷却显示

**实施范围**　接好 [GPSkillCooldownWidget](../../Source/GPlan/UI/GPSkillCooldownWidget.h) 和 PlayerController 的 SkillBarClass / SkillBar。控件只观察冷却，沿用 04A 的技能、输入和 GE。不要改 Content、血条、闪避或结算逻辑。

- [x] 本地控制器配置了 SkillBarClass 才创建技能栏，指定所属玩家并加入视口，EndPlay 移除。结算后隐藏，避免技能栏遮挡结算操作。未配置也能单独测试 04A。
- [x] 每个冷却控件使用自己的 CooldownTag，观察所属玩家 PlayerState 的 ASC。首次绑定即查询，支持冷却中途创建。重复构建或 PlayerState 重新复制时解除旧订阅。缺少目标或标签时安全返回。
- [x] 监听冷却标签变化，按标签查询活动 GE 的剩余秒数与总时长。只在冷却中用短间隔 Timer 重查 ASC，禁止 Tick 和手工倒数，禁止写死时长。多个匹配项取剩余时间最长的同一条效果。通过 OnCooldownUpdated 通知蓝图，剩余比例限制在 0 到 1。自然到期或提前移除时停表、归零，销毁时清理计时器和委托。

**04B 编辑器配置**　用户创建继承 GPSkillCooldownWidget 的 `WBP_SkillCooldown`，在 OnCooldownUpdated 更新剩余进度和秒数。新建普通 UserWidget `WBP_SkillBar`，放入该控件，实例标签填 `Cooldown.RadialBurst`，将技能栏指定给控制器 Skill Bar Class。后续闪避复用同一控件。按 D2 检查修改 GE 时长、提前移除、重开和重复激活。

- [x] 用户确认 Skydive 已完成 WBP_SkillCooldown、WBP_SkillBar 和控制器配置，两个控件编译通过。后续在技能栏复制单个冷却实例，只改新实例标签，勿改共享控件的类默认值。
- [ ] 与 E1 一起检查两技能独立倒计时和重开后的显示，剩余 D2 边界留到回归。

## GAS-05

**闪避时短暂无敌，结束或打断后可正常受伤。** 入口见 [GPGA_Dodge.cpp](../../Source/GPlan/AbilitySystem/GPGA_Dodge.cpp)。

**单机范围**　位移、无敌、收尾、可选的 Lyra 动画表现。已有输入和冷却 UI，资产由编辑器指定。当前闪避按 ServerOnly 执行，角色多播播放表现。旧版双端已验证静止前闪，新版后撤仅验证单机，未接客户端方向传输和联机预测。

- [x] 控制器 DodgeAction 的 Started 和环射复用 TryActivatePlayerAbility。GetDodgeDirection() 只读当前移动轴，无输入时第一、三人称沿镜头水平后方，俯视角沿角色后方。
- [x] 从当前 Avatar 获取控制器，激活时只取一次方向。检查权威、Avatar 一致、存活、对局、移动组件/模式、水平向量、有限正值参数，以及带 `State.Invulnerable` 的无敌 GE 和有限正时长冷却 GE，再 CommitAbility。保留 `State.Dead` 阻止和 `State.Dodging` 激活标签。
- [x] 使用 UE 5.5 `UAbilityTask_ApplyRootMotionConstantForce` 通过 CharacterMovement 执行水平位移。Strength = 距离 / 时长 / 曲线均值，StrengthOverTime 传入速度倍率曲线。最后一帧按剩余时间计算，离散步长会造成距离误差。无曲线或采样无效时回退匀速。启用重力，结束只清零水平速度，恢复物理交互。
- [x] 校验冷却 GE 授予 Cooldown.Dodge。原地序列按角色局部前后左右选择，斜向位移保持原方向。动态 Montage 根据位移时长调速，跳过启用根运动的动画，取消时仅停本次 Montage。FullBody 插槽在动画图最终输出之前。
- [x] 应用独立时限 GE 授予 `State.Invulnerable`，保存本次句柄。`EndAbility` 统一移除仍有效的本次效果并重置句柄，不会移除其他来源效果。GE 可先于位移自然到期。无 Tick 轮询或直接改位置。
- [x] PlayerState ASC 跨 Pawn 保留时，`GPPlayerCharacter::UnPossessed` 在旧 Avatar 仍匹配时按技能标签取消闪避，之后才执行原解绑清理。死亡复用 `CancelAllAbilities`，GameMode 结算委托取消本技能。
- [x] 只有闪避授予 State.BlockWeaponFire。最后一个停火来源结束且仍按住才恢复，重叠的环射不延长停火。详见 [D2、E1、E2 记录](../Tests/Combat.md)。
- [x] 第一人称不切镜，使用 UpperBody 插槽，只混合左右锁骨以下的动作。其他观察者及本机第三人称、俯视角使用 FullBody。所有视角位移都使用同一套时长计算。

**编辑器**　已配置。距离 600 cm，关闭 Use Animation Duration，四向统一使用 Dodge Duration 0.75 秒。无敌 0.25 秒，冷却 2 秒。GA_Dodge 的 Dodge Speed Curve 指向同目录的 Curve_DodgeSpeed。横轴 0～1，纵轴非负，当前线性关键点 (0, 0.2)、(0.06, 2.2)、(0.2, 2.2)、(0.54, 0.5)、(1, 0.2)。手臂幅度在 ABP_GPPlayerCharacter 的 GP_AimedPose 后调 Layered Blend per Bone 权重。**完成依据**　E1、E2。

### 闪避手感自测

停止 PIE，打开 `Content/GPlan/AbilitySystem/Abilities/GA_Dodge`，在「类默认值」搜索 Dodge。每轮只改一项，编译后在同一段平地对比，满意再保存。

| 想调什么 | 修改位置 | 影响 |
|---|---|---|
| 动作和位移总时长 | 取消 Use Animation Duration，Dodge Duration 填 0.75 秒 | 所有方向按指定时间结束，动画播放速度跟着变。重新勾选恢复各方向原速 |
| 位移距离 | Dodge Distance（厘米） | 时长不变时，距离越远速度越快 |
| 起步爆发与收势 | 打开 Curve_DodgeSpeed，调整曲线形状 | 横轴为总时长的比例，改变总时长无需重画曲线 |
| 无敌时间和冷却 | GE_Invulnerable_Dodge、GE_Cooldown_Dodge 的 Duration Magnitude | 与位移时长分开配置 |

## GAS-06

- [x] 新增 5 项战斗自动化，与 3 项闪避测试全部通过。已跑单机组合和死亡打断，见[回归记录](../Tests/Combat.md#gas-06-回归)。
- [x] 构建 Editor 和 Game，核对[真实调用链](../Architecture.md)。源码未发现失效 TODO。旧 HealthComponent 兼容子对象保留，AnyDamage 入口已关闭。
- [x] 完成[迁移复盘](GAS-Retrospective.md)。完整联机验收放到后续阶段。
- [ ] 按[验收表](../Tests/Combat.md)补剩余场景。优先在首个远程敌人接入后测试射击遮挡、受伤后创建血条、失败界面和重开。换 Pawn、独立无敌 GE 与取消另测。
