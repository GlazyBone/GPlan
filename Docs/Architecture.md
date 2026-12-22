# GPlan 架构

**玩法目标**　玩家用三种视角在同一竞技场战斗，依靠射击、环射和闪避应对递增波次。先保证单局可以结束和重开，再验证双人合作。实际完成度见 [进度](Progress.md)。

## 当前可追踪的源码路径

源码根目录为 [Source/GPlan](../Source/GPlan)。下面描述当前调用关系，蓝图实际覆盖值以编辑器为准。

| 目录 | 类型与职责 |
|---|---|
| Framework | `AGPPlayerController` 绑定 Enhanced Input，向当前 Pawn 发命令，并管理本地血条、单局结算和重开。`AGPGameMode` 在权威端统计击杀并统一决定胜负。`AGPPlayerState` 已创建玩家 ASC 和属性集。 |
| Characters | `AGPCharacterBase` 转发 HP/MaxHP 变化并防止重复死亡。玩家死亡后停止瞄准、射击和移动。Dummy 停移动、关碰撞、播放死亡动画并由权威端上报击杀。 |
| Combat | `UGPWeaponComponent` 装备和转发，`AGPWeaponBase` 管射速、枪口和弹丸生成。`AGPProjectile` 负责命中并投递 GE。Dummy 的旧 `UGPHealthComponent` 仅保留对象兼容蓝图，已关闭 AnyDamage 入口。 |
| UI | `UGPHealthBarWidget` 订阅目标 HP 委托，控制器复用玩家 HUD，Dummy 自持屏幕空间血条。`UGPMatchResultWidget` 显示结果和击杀数并转发按钮重开请求。控制器响应 GameMode 的统一结算事件，IA_Restart 与按钮共用单机关卡重载入口。 |
| AbilitySystem | `UGPAttributeSet` 管 HP、MaxHP 与一次性 Damage。`GPGameplayTags` 定义原生标签。`UGPGA_RadialBurst` 调用武器生成弹丸，`UGPGA_Dodge` 通过根运动任务位移并施加限时无敌。 |

```text
Input_StartFire → StartWeaponFire → 未被技能阻止时 SetWeaponFiring → WeaponComponent::StartFire
→ WeaponBase::StartFire → FireOnce（按住时由 Timer 重复）
→ SpawnProjectileAt → SpawnActorDeferred → InitProjectile → FinishSpawningActor
→ OnHit → 来源 ASC 创建 Spec 并写入 Data.Damage → ApplyGameplayEffectSpecToTarget
→ 目标 AttributeSet 消费 Damage → SetHP → HP 归零时 HandleDeath
├─ Dummy → OnDeathStarted → GameMode::NotifyEnemyKilled
└─ 玩家 → OnDeathStarted → PlayerState 标记本次生命结束 → GameMode::NotifyPlayerDied，玩家停火、取消瞄准并禁止移动
GameMode::FinishMatch → OnMatchEnded(bWon, FinalKills) → 本地 PlayerController 停止战斗输入并显示结果
→ BTN_Restart / IA_Restart → RequestRestart → OpenLevel(当前地图)
```

瞄准由角色提供。俯视角用鼠标射线与枪口高度平面求交，枪口在鼠标点前方时有防反向逻辑。当前第一、第三人称的 GetAimTargetLocation 会取屏幕中心目标，但 FireOnce 只在俯视角把它换算为枪口方向。第一、第三人称最终沿 GetAimRotation 的基础瞄准旋转发射。近距偏差和枪口遮挡列入武器阶段。

命中日志写在应用 Spec 返回之后。即时效果执行期间可能已同步触发死亡、击杀和胜利通知。日志中的子弹伤害是投递值，实际损失以目标的 HP 变化为准。

## 阶段二目标

### 所有权与生命周期

| 对象 | ASC 的 OwnerActor | ASC 的 AvatarActor | 初始化时机 |
|---|---|---|---|
| 玩家 | `AGPPlayerState` | 当前 `AGPPlayerCharacter` | 服务端 `PossessedBy`，客户端 `OnRep_PlayerState` |
| 靶子及后续敌人 | 敌人自身 | 敌人自身 | `BeginPlay` |

玩家换 Pawn 时，PlayerState 可以继续存在。ASC 需要换 Avatar、清理旧委托并重建角色状态。重复初始化不得重发技能、回血或叠加回调。敌人生命周期短，组件与属性跟随敌人销毁。共用基类只处理两者共享的状态、事件与死亡，保留相机和动画在各自子类。

### 伤害与死亡

```text
普通射击 / 环射 → 同一武器生成入口 → Projectile 命中
→ 来源 ASC 构造 GE_Damage（SetByCaller 填 Data.Damage）
→ 目标 ASC 应用 → AttributeSet 消费 Damage → 更新 HP
├─ 属性变化 → 角色 OnHPChanged → UI
└─ HP 归零 → HandleDeath → 停止战斗、死亡表现、权威端上报一次
```

- 同一目标只有一个 HP 来源。迁移时同步切换命中入口和 Dummy 死亡订阅，避免 GE 与旧组件同时扣血。
- 服务器决定伤害、死亡、击杀和胜负。客户端根据复制属性、死亡状态和技能状态更新表现。`OnRep_IsDead` 也会调用 `OnDeathStarted`，表现可复用，计数只在权威端执行。
- UI 绑定后主动读取当前值，随后监听变化。客户端显示共享胜负时需要可复制的状态，不能依赖客户端访问 GameMode。

### 技能与输入

```text
IA → PlayerController::Input_* → 当前 Pawn 的 ASC → 按技能标签尝试激活
→ 检查条件 → CommitAbility → 执行 → 正常结束或取消并清理
```

输入只表达意图。技能负责激活、冷却与生命周期，武器生成弹丸，角色移动组件执行带碰撞的位移。持续射击保留现有 Timer。GameplayEffect（GE）资产配置冷却和无敌时长，蓝图负责资产关联与表现。沿用引擎 ASC 和项目已有属性集。

- 角色分开记录开火键意图和实际连射。需要停火的技能在 Activation Owned Tags 授予 `State.BlockWeaponFire`。角色只监听该标签，首个来源出现时停火，最后一个来源消失且仍按住才立即恢复。松开、取消输入、换人、死亡或结算清除请求。闪避授予此标签，环射只保持 State.RadialBursting 1 秒，允许同时开火。冷却不阻止普通开火。
- 闪避激活时采样一次当前移动轴。有输入时沿输入方向闪避，无输入时第一、三人称向镜头水平后方闪避，俯视角向角色后方闪避。途中按键不重新选方向或修改距离，结束后恢复正常移动。三视角均不自动切镜，动作期间不手动切入或切出第一人称。
- 权威端通过角色的 MulticastDodgeAnimation 发送原地动画序列、Slot 和时长。本地控制且为第一人称时使用 FirstPersonDodgeSlot（UpperBody）。其他观察者保留 FullBody，专用服务器跳过表现。中断只停止本次动态蒙太奇。该通知不传输位移，客户端方向同步和预测留到联机阶段。
- ABP_GPPlayerCharacter 缓存 AimOffset 后的 GP_AimedPose。UpperBody 只从左右 clavicle 分支混合 35% 的动作，再执行原有左手 Two Bone IK。颈部沿用基础姿势。最终输出前仍有 FullBody。短动作可复用双臂层，左手单独施法以后需要独立遮罩与握枪 IK 权重。
- GA_Dodge 使用可配置时长和 Curve_DodgeSpeed 倍率曲线。按曲线面积归一化基础速度，根运动仅覆盖水平方向。无敌时长、下落和碰撞独立。闪避临时关闭移动组件的物理推力并在结束或取消时恢复。玩家网格忽略 EnemyCharacter，胶囊保持阻挡。静态 Dummy 的胶囊仅参与查询和扫掠，禁止踩踏，掉落时收起屏幕空间血条，存活落地后恢复。

### 菜单和输入（计划，核心玩法完成后接入）

- 单机局内由 PlayerController 管理当前打开的界面、焦点、光标和输入模式。GameMode 继续裁定胜负。暂停不触发结算，结算后不再打开暂停菜单。
- ESC 打开暂停菜单时停止连射、瞄准等持续操作并暂停单机世界。恢复时按当前相机模式还原输入与光标，避免松键事件丢失导致继续开火。预留暂停期间可用的返回操作。联机阶段菜单只拦截本地操作。
- 新增战斗输入从控制器统一检查对局状态，保留释放、取消路径。Enter 只在结算后重开。以后暂停菜单的重开按钮单独检查来源，与结算复用一次性重载逻辑。
- 主菜单和暂停菜单共用设置页。控件发出请求，控制器处理开始、返回和重开，画质等引擎设置交给 GameUserSettings。首个单机包前检查设置保存和返回时的焦点。

## 后续扩展点

- [武器与持枪动画计划](Systems/Weapons.md) 记录手枪与主武器槽、战斗姿态、第一人称瞄具对齐、背包和小地图的接入顺序。

- 环射计划用左手施法，保留右手射击。制作分层动画时检查左手握枪 IK 与施法的混合。可追击的近战敌人接入后，再试施法瞬间的周身冲击波。由权威端对范围内存活敌人按目标去重、检查遮挡并水平推开，避免每颗电磁球重复击退。击退距离与敌人恢复追击的时间一起调，视觉波纹后补。

- 玩家枪械计划采用即时命中（Hitscan），从准星或鼠标瞄准点确定目标，再校验枪口至目标的遮挡。使用短暂的 Niagara 曳光表现连接枪口与实际命中点。视觉光束不重复结算伤害。敌人武器保留现有方案，另行决定。
- 环射保留角色腹部高度的水平实体弹丸，后续用独立的技能弹丸类和 Niagara 制作电磁球。视觉尺寸、碰撞半径、飞行速度分开调。先让技能能独立选弹丸，再切换玩家枪械，避免环射依赖步枪的 ProjectileClass。两路共用 GAS 伤害投递和 Data.Damage 结算，保留各自命中来源。当前均未切换。

- 真实敌人提供独立于玩家相机的瞄准方向，复用伤害与死亡。波次逻辑读取配置中的数量、间隔和存活上限。
- 先验证同一敌人仅计数一次，再改胜利条件为最后一波完成。后续装备通过可追踪的 GE 修改属性，卸下时只移除自己的效果。
- 联机阶段核对输入意图、服务器生成和远端表现。现阶段的复制声明不能单独证明网络流程可用。
