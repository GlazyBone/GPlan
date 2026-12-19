# 阶段二 · 编辑器验收表

在 `GP_TestMap` 中运行 PIE。记录测试日期、模式、资产参数和失败复现步骤。首次先测 A1、A2，后续每次运行当前任务和受影响的旧用例。只在观察到预期结果后将“待测”改成“通过”。完整网络验证另行记录。

| 编号 | 操作 | 通过条件 | 结果 |
|---|---|---|---|
| A1 | 进入地图，查看 LogGP 中的玩家和 Dummy 初始化信息 | 玩家 Owner 为 GPPlayerState，Avatar 为当前角色。Dummy 两者均指自身。初始 HP/MaxHP 为 100/100 | 用户确认 GAS-01 编辑器回归正常；未提供独立用例日志与数值记录 |
| A2 | 重复接管 Pawn，切换三视角并按住、松开开火键。另测开火中换人并切回 | 无重复订阅或意外回血，旧角色不再收回调，松开或失去控制即停火。GAS-01 仍能通过旧路径击杀 Dummy | 用户确认 GAS-01 编辑器回归正常；专项脚本 `1,0,1,0,0,0` 通过。未提供本轮 PIE 细节 |
| B1 | 100 HP 的 Dummy，固定每发 25，逐发命中 | GAS HP 依次为 75、50、25、0，Damage 每次归零。仅第四发触发死亡和一次击杀，旧组件无扣血日志 | 单机无界面通过，用户 PIE 基础射击正常 |
| B2 | 低血量目标同帧多发致死，另测超过剩余 HP 的伤害 | HP 下限为 0，死亡、计数、胜利通知均不重复 | 5 HP 同帧双弹只计一次，第二发未观察到命中回调。玩家双命中只死亡一次 |
| B3 | 测试自伤、同阵营、墙体、无 ASC 物体、缺少 Source ASC 和 GE 配置 | 非法目标不扣血，普通环境/无 ASC 碰撞销毁且不输出 Warning；必要 GAS 配置缺失有诊断，不回退旧伤害 | 碰撞默认值已核对，缺失配置和非法目标的运行验证待补 |
| B4 | 100 HP 时直接将 MaxHP 降到 60，再测试低于 1 的值；另测试持续 GE 改变 MaxHP 并等待到期。测试 0 和负值伤害 | 所有修改路径下 HP 不超过 MaxHP，MaxHP 至少为 1。MaxHP 提升或 GE 到期不会自动回血。非正伤害不扣血、不残留 | 0 和负值弹丸后玩家 HP 不变、Damage 为 0。MaxHP 各路径待测 |
| C1 | 在已受伤时创建血条，敌方弹丸命中玩家直至死亡 | 初次显示和后续变化正确，死亡后无法继续移动、射击和释放技能 | 敌人血条 PIE 正常。单机无界面玩家血条随受击和换人刷新，死亡后停火、禁移动。受伤后首次创建、玩家 HUD 画面与技能待测 |
| C2 | 分别触发胜利、失败并重开，检查角色和 UI | 结果只出现一次，重开无残留计时器、死亡标签或旧血条订阅 | 无界面已验胜负、Enter 门控与重载。用户 PIE 已验胜利画面、点击和 Enter 重开。三视角焦点、同帧胜负竞争及旧订阅等仍待验 |
| D1 | 开阔地环射，先设 4 发再设 24 发 | 水平夹角分别为 90°、15°，首尾不重叠、不互撞、不自伤，主表现一次 | 用户确认环射与贴墙等边界 PIE 正常，电磁球表现留至后续 |
| D2 | 冷却中连按并持续普通射击，冷却结束再释放 | 释放打断连射，只在技能结束且开火仍按住时恢复 | 双技能冷却用户 PIE 通过，停火与恢复无界面通过 |
| E1 | 三视角分别测试横移、反向瞄准、无输入和贴墙闪避 | 按目标移动方向位移，距离与配置相符，不穿墙，冷却不可绕过 | 原版三视角有输入时用户 PIE 正常。新版方向、位移和镜头数据已测，贴墙与画面待验 |
| E2 | 在无敌前、期间和结束后分别受击，再测试取消、死亡及其他来源的无敌 | 只有有效无敌期免伤，结束恢复扣血，打断不残留也不移除其他来源效果 | 敌方弹丸已验证无敌中、位移后半段和结束后。其他来源与打断待回归 |
| F1 | 连续组合开火、切视角、环射、闪避、死亡、重开 | 无输入卡死、冷却失效、重复击杀或旧 Pawn 回调 | 待测 |

## C2 单局胜负与重开

1. 胜利局按住开火打死最后一只 Dummy。核对最终计数、一次 OnGameWon 和一份胜利面板，确认连射停止。失败局在达标前让玩家受到真实敌方弹丸致死，核对失败面板与当时击杀数，不触发 OnGameWon。
2. 同帧先后触发两种终局事件，交换触发顺序复测。先到的有效结果和当时的计数保持不变。重复广播、迟到的命中与持续按住的输入不能重复结算。
3. 对局中按重开键应无效。结算后分别用按钮和按键重开，连按或同时触发只重开一次。检查三视角下鼠标可点击，结算后不能继续战斗。
4. 完整重载当前关卡后，确认 0 击杀、玩家 100/100、五只靶子复原、无旧面板或重复 HUD、没有旧连射 Timer。恢复控制后再打一次验证单次扣血与唯一胜负通知。
5. 临时测试的无界面命令可从本机 `W:\AI_Workspace\Codex\GPlan\Temp` 取材。胜利用 `GAS03A-Dummy-20261218-155050-Binaries.txt`，失败用 `GAS03B-Check-20261218-183913-HUD-Binaries.txt` 的前 35 帧。去掉旧的 Summon 玩家及 Possess 步骤，保留测试步枪。读取实际结果与重载后的世界状态。此项不能代替按钮、焦点和输入模式 PIE。

## D1、D2 环射

1. 04A 在开阔地用俯视角测试。设 4 发，按住一次只应出现一轮十字形弹幕。改为 24 发，检查 15° 间隔、无重叠、无自伤，单轮只触发一次表现。命中沿用普通伤害 GE。
2. 贴近薄墙，让墙到角色中心的距离小于生成半径，确认墙后目标不会隔墙受伤。武器使用 AlwaysSpawn，需在生成前检查中心到生成点是否被遮挡。部分方向被挡不能卡住技能。
3. 持续射击时释放技能应暂停连射。技能结束且仍按住时恢复，途中松手不能补射，重叠时须全部结束。冷却内无效激活不能打断普通射击。切换视角不影响水平弹幕。死亡、结算后不得再发射。
4. 重复初始化或换同类 Pawn 后检查 ASC 只授予一次，技能从新角色位置发射。04B 将 GE 时长改为另一数值，核对显示、就绪时机与实际激活一致。

## E1、E2 闪避

1. 三视角分别测试静止、横移、斜向、同帧按方向与闪避。第三人称横移后松手再转镜头，静止冲刺跟随镜头水平朝向。俯视角角色朝右时按住向左移动再闪避应向左，松手再闪避应向右。四向动画相对角色选择，斜向位移不被改成直线轴方向。换新 Pawn 后不得沿用旧方向。
2. 开阔地比较静止和持续移动下的位移。贴墙不能穿过或结束后继续高速滑动。按住只触发一次，冷却中连按无效。连射时松开应正常停火。
3. 先环射再闪避，两条进度独立，任一技能就绪不影响另一技能。结算隐藏技能栏，重开只有一份。验证仅当冷却结束后才允许再次激活。
4. 闪避前、无敌期和无敌结束后分别接受同一来源伤害。必要时临时放慢单机测试时间，区分 0.25 秒无敌与 0.5 秒位移。死亡、换 Pawn、主动取消及结算应清理本次位移和无敌。叠加另一来源的无敌再取消闪避，独立来源应保留到自身结束。
5. 在平地用可测距离参照物，静止前闪目标约 450 cm，允许帧步进差异。再按住 W 连续赶路，观察结束归零后重新加速是否突兀。检查第一人称镜头、瞄准和非瞄准下的 Slot、武器与手部 IK；未配动画时位移仍应生效。

## 复现记录

### 2026-12-19 · GAS-05 手感与技能停火

用户已在 PIE 确认三视角有方向输入、技能释放及两个独立冷却控件正常。以下为调整后 GP_TestMap 无界面单机数据，30 FPS，日志位于 `W:\AI_Workspace\Codex\GPlan\Logs`。

- 第三人称角色 Yaw 90°、控制器 Yaw 0°，无输入位移 X +450、Y 0。按住开火触发环射时第 12 帧停火、第 14 帧恢复。冲刺期间新按开火，结束后恢复。见 `GAS05-Third-20261219-195936.log`。
- 第一人称按住开火，闪避中释放环射，技能重叠时无普通射击，结束后恢复单一武器 Timer。胶囊和镜头沿 X 同步前进 15 步各约 30 cm。见 `GAS05-Held-20261219-195901.log`。环射收尾期松手不补射，冷却内按 Q 不打断，见 `GAS05-RadialKeyUp-20261219-200317.log`。
- 借用敌方 Dummy 发射三颗 25 伤害弹丸。第 22 帧记录免疫，HP 100；第 31 帧仍在位移，HP 75；第 41 帧已结束，HP 50。期间松开左键，未恢复射击。见 `GAS05-Immune-20261219-195915.log`。
- 临时运行探针开启骨骼刷新，四方向各读到对应 MM_Dash 序列，FullBody 全权重各 12 帧，右手骨骼随动作移动。见 `GAS05-FourWay-20261219-200101.log`。不能代替实际画面和持枪贴合度验收。原有两处 DefaultSlot 仍有运行警告。
- `GAS05-Polish-20261219-195834-Tests.log` 两项自动化通过。检测插件曾残留于临时构建清单，已恢复常规构建并确认不加载插件可启动。最终 `GAS05-Final-20261219-200215-BP.log` 19 个项目蓝图编译通过，未改 .uproject。

### 2026-12-19 · 闪避复核

- 本机 5.5 的 AbilityTask 令 Force = WorldDirection × Strength，FRootMotionSource_ConstantForce::PrepareRootMotion 将结果作为速度。原公式理论位移约 2571 cm，现用 450 / 0.35 cm/s。方向测试覆盖反向移动、松开回正、斜向和四向动作选择。距离测试调用引擎根运动源，21 个等长步累计 450 cm。未模拟真实碰撞、动画图或 GAS 生命周期。
- GPlanEditor 和 16 个项目蓝图编译通过。首次无界面启动测试带 -NoShaderCompile 时，编辑器在 Shader 统计初始化处断言。移除该参数、关闭分析后重跑，GPlan.Dodge.Direction 和 GPlan.Dodge.Distance 均成功，退出码 0。日志目录 `W:\AI_Workspace\Codex\GPlan\Logs` 下 `GAS05-Review-20261219-184249-{UBT,BP}.log` 及 `GAS05-Review-20261219-184336-Tests.log`。
- 只读确认 ABP_GPPlayerCharacter 的骨架声明兼容 Lyra 骨架。四个 MM_Dash 序列均关闭根运动、锁定根骨。文件元数据不能证明动画图中的 Slot 播放正常，须在 E1 核对实际效果。

### 2026-12-19 · GAS-05 闪避运行逻辑

- `GPGA_Dodge` 已完成方向/状态/参数/效果配置校验，使用 Root Motion Constant Force AbilityTask 与独立限时无敌 GE。`EndAbility` 只移除本次句柄，任务完成归零速度；死亡、Pawn 切换和结算会取消闪避。没有修改 Content。GPlanEditor Win64 Development 编译成功；`Content/GPlan` 中 16 个 BP/ABP/GE/WBP/GA 命名蓝图编译 0 错误、0 警告、0 加载失败。日志在 `W:\Unreal Projects\GPlan\Saved\Logs\GAS05-UBT.log` 和 `W:\AI_Workspace\Codex\GPlan\Logs\GAS05-BP-Final-20261219-183637.log`。尚未在编辑器检查技能蓝图参数、无敌/冷却 GE 标签及时长、输入资产授予，也未运行 PIE。E1/E2、射击与环射并行、双冷却独立性均待测。

### 2026-12-19 · 04B 配置和 05 接口

- 用户确认 Skydive 完成冷却控件。05 输入接口与技能骨架已编译，16 个项目蓝图通过。位移和无敌尚未实现，E1/E2 待测。

### 2026-12-19 · 04A 用户 PIE 和 04B 代码复核

- 用户确认发射位置、环射和先前列出的边界测试正常。04B 复核后编译现有 14 个项目蓝图通过。待创建两个 WBP 后确认首次就绪、按键后进度从满降至空、剩余秒数归零、结算后隐藏、重开无重复控件。改 GE 时长后显示应跟随，提前移除时不继续倒计时。

### 2026-12-19 · GAS-04A 与 04B 骨架

- 04A 运行代码和 04B 控件接口已通过 Editor 构建。现有 12 个项目蓝图编译无错误或警告。新环射 GA、冷却 GE、IA 和技能栏未创建，未运行 D1、D2。贴墙用例需同时检查墙体是否阻挡 Visibility。

### 2026-12-19 · GAS-03C 用户 PIE

- 用户确认清完敌人出现胜利结算画面，按钮和结算后 Enter 各自都能重开。失败画面和三视角焦点未单独报告。

### 2026-12-18 · GAS-03C 源码接入

- `AGPGameMode` 在权威端忽略终局后的通知，并以首次有效胜负事件锁定状态和击杀数。达到 `KillsToWin` 时先完成状态更新，再广播旧 `OnGameWon` 与统一 `OnMatchEnded(bWon, FinalKills)`。玩家 `OnDeathStarted` 只在权威端上报，GameMode 校验死亡 Pawn 仍是首个玩家控制器当前 Pawn。
- 本地 `AGPPlayerController` 监听统一结果，停止持续开火、瞄准和移动，拦截移动、视角、跳跃、瞄准、开火及相机切换输入。按 `MatchResultWidgetClass` 创建单份 `UGPMatchResultWidget`，按钮委托和 `RestartAction` Started 都调用 `RequestRestart`。该入口要求本局已结束、世界为单机且未开始重开，再用当前关卡名调用 `OpenLevel`。EndPlay 解绑结算与血条委托并移除控件。
- 用户配置结算面板和输入后，PIE 出现 5 杀且无面板、Enter 无效。启动日志报 `Unable to bind delegate to 'HandleMatchEnded'`。控制器回调漏标 UFUNCTION，导致 GameMode 判胜后控制器的 bMatchEnded 仍为 false。补标后重新运行 UHT 并构建 Editor，12 个蓝图编译通过。
- 2026-12-18 无界面单机复测（GP_TestMap）。两局第 3 帧注入 Enter 均无重载，第 26 帧分别结算，第 33 帧读回“胜利 / 击杀 5”和“失败 / 击杀 0”，结算时光标已启用。第 38 帧再次注入 Enter，第 41 帧各重载地图一次。重载后结算控件引用为空、光标隐藏、玩家 HP 100。日志目录 `W:\AI_Workspace\Codex\GPlan\Logs`，文件 `GAS03C-Victory-20261218-211038.log` 和 `GAS03C-Defeat-20261218-211046.log`。按键为 Enhanced Input 测试注入，未实际点击按钮，也未从 PIE 视口检查显示及焦点。

### 2026-12-18 · GAS-03B 血条代码接入

- `UGPHealthBarWidget` 按当前角色绑定 `OnHPChanged`，仅清理本实例的动态委托和 EndPlay 委托。手动设置目标、NativeConstruct 和属性变化共用首读/比例刷新。目标结束生命周期时清空目标并隐藏 Widget。
- 本地 `AGPPlayerController` 创建并复用配置的玩家 Widget，Pawn 变化时换目标；玩家完成 PlayerState ASC 初始化后主动刷新，覆盖 Pawn 先于 ASC 就绪的时序。Dummy 的屏幕空间 WidgetComponent 在 BeginPlay 指向自身，死亡时隐藏，组件碰撞关闭。
- 用户已完成两个 WBP 和对应类配置，确认敌人血条 PIE 正常。UE 5.5.4 单机 `-game -nullrhi` 的实际玩家 Widget 进度依次为 1、0.75、0.5、0.25、0、1，TXT_HP 参数对应 100、75、50、25、0、100（上限 100）。同一份 HUD 的观察目标由 Pawn 0 变为 Pawn 1。被击中的 Dummy 血条降至 0.75，另外四个维持 1。未验证玩家屏幕布局和伤后才创建 UI。日志为 `W:\AI_Workspace\Codex\GPlan\Logs\GAS03B-Check-20261218-183913-HUD.log`。

### 2026-12-18 · GAS-02 / 03A · GP_TestMap

- 用户确认 GAS-02 编辑器测试正常。PIE 日志两次达到 5 杀，每局各输出一次 Level Cleared。最后一局第 239 帧的弹丸 109 先触发死亡、击杀、胜利，再由 OnHit 打印投递值，同一次即时 GE 调用内完成。
- 以下为 UE 5.5.4 单机 `-game -nullrhi`，日志目录为 `W:\AI_Workspace\Codex\GPlan\Logs`。测试操作只改变运行时对象。当前地图测试命令保存在同级 Temp 的对应 `*-Binaries.txt`，依赖出生位置和对象编号，复用前需核对。
- `GAS03A-Dummy-20261218-155050.log` 中步枪调用 SpawnProjectileAt 对 Dummy 6 发射四颗 25 伤害子弹。HP 为 75、50、25、0，每次 Damage 均为 0，无旧组件扣血日志。最后一只 Dummy 2 余 5 HP 时同帧发射两颗 25 伤害弹，死亡关碰撞后实际仅记录一次命中，最终 5 杀、一次胜利。
- `GAS03A-Player-20261218-155000.log` 中临时步枪以 Dummy 2 为 Owner，改用 BP_EnemyProjectile，从玩家出生点后方 235 cm 向 +X 发射。按住射击时四发 25 点依次扣至 75、50、25、0。死亡后 MOVE_None，连射 Timer 采样 1、0、0、1（生前、死后、死后重按、接管新 Pawn 并开火）。死后可切换第三人称。新 Pawn 100/100，旧 Pawn 仍标记死亡。
- `GAS03A-Player-20261218-155022.log` 中同一 Pawn 解除控制后接回，受伤时保留 75 HP，死亡后仍为 0。0 和负值输入未改变 HP，随后同帧两颗 150 伤害敌方弹均命中，只进入一次玩家死亡状态。以上未验证 Widget、技能取消、瞄准视觉、联网或整局重开。

### 2026-12-18 · A1/A2 · UE 5.5.4 单机 -game -nullrhi

- `GP_TestMap` 中 1 名玩家与 5 个 Dummy 的 ASC 归属、初始 100/100 符合预期。先解除控制并重新接管 A，再从 A 切到 B、从 B 切回 A。离任角色的 PlayerState、ASC、AttributeSet 均为 None，Avatar 正确跟随新角色。见 `GAS01-Retest-Swap.log`。尚未在受伤状态下验证回血和回调次数。
- **换人停火**　A 正常按下再松开 IA_Fire 可停火。A 再按住，切到 B 后松开，切回 A 时不再按键。期望 A 失去控制即清理开火状态，实际 A 的 FireOnce 循环仍在，切回后产生新弹丸。松开事件通过 PlayerController 的 GetPawn() 发给了 B。
- **复测**　关闭编辑器，先编译 GPlanEditor。在本机 W 盘 Codex 的 GPlan 目录运行 `Scripts/Test-GAS01FireSwap.ps1`。六次采样依次为正常开火、松开、再开火、换人后松开、切回、测试强制清理。预期计时器数 `1,0,1,0,0,0`，本次为 `1,0,1,1,1,0`。日志在同级 `Logs` 目录。脚本仅检查单机定时器，不能代替三视角 PIE。
- **修复复测 · 2026-12-18**　`AGPPlayerCharacter::UnPossessed` 在父类解绑前调用 `StopWeaponFire()` 和 `SetIsAiming(false)`。编译 `GPlanEditor Win64 Development` 通过。`Test-GAS01FireSwap.ps1` 结果为 `1,0,1,0,0,0`，通过。日志：`W:\AI_Workspace\Codex\GPlan\Logs\GAS01-FireSwap-20261218-105458.log`。这只验证无界面下旧武器循环 Timer 清理，尚未覆盖三视角 PIE 和旧伤害击杀。

每条写明用例编号、运行环境、配置、操作顺序、期望值、实际值、日志摘要和修复后的复测结果。编译结果另外记入 [开发进度](../Progress.md)。

## 蓝图检查

编译 Editor 后在项目根目录运行以下 PowerShell。检查范围限于 `Content/GPlan` 内以 BP、ABP、GE、WBP 或 GA 为前缀命名的蓝图。新增其他命名方式时同步扩展筛选。命令行检查无法验证输入、碰撞或手感。

```powershell
$root = (Resolve-Path -LiteralPath 'Content').Path
$assets = @(Get-ChildItem 'Content/GPlan' -Filter '*.uasset' -File -Recurse |
    Where-Object { $_.BaseName -match '^(BP|ABP|GE|WBP|GA)_' } |
    ForEach-Object {
        $relative = $_.FullName.Substring($root.Length).Replace('\', '/')
        '/Game' + ($relative -replace '\.uasset$', '') + '.' + $_.BaseName
    })
if (!$assets.Count) { throw '未找到蓝图，请核对工作目录' }
$work = 'W:\AI_Workspace\Codex\GPlan'
$env:TEMP = $env:TMP = "$work\Temp"
New-Item -ItemType Directory -Force -Path "$work\Temp","$work\Logs" | Out-Null
$id = 'GPlan-BP-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
$log = "$work\Logs\$id.log"
Set-Content -LiteralPath "$work\Temp\$id.txt" -Value $assets -Encoding ascii
$project = (Resolve-Path -LiteralPath 'GPlan.uproject').Path
& 'W:\UE5\UE_5.5\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' $project -run=CompileAllBlueprints `
    "-AllowListFile=../../AI_Workspace/Codex/GPlan/Temp/$id.txt" -unattended -nullrhi -nop4 -nosplash -nosound `
    -NoShaderCompile -NoPause "-abslog=$log" -stdout
if ($LASTEXITCODE) { throw "蓝图编译失败，请检查 $log" }
$checked = @(Select-String 'Loading and Compiling:' -Path $log |
    ForEach-Object { ($_.Line -split "'")[1] })
if (Compare-Object $assets $checked) { throw '实际编译清单与预期不一致' }
```
