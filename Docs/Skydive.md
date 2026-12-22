# GPlan 编辑器协作

先在普通会话确定需求、资产名和验收结果，打开目标页面后再启动 Skydive。完成一组可检查的操作就停下，关掉监听。编译、等编辑器启动和讨论方案留在会话外。编译和保存只针对本次资产，避免 Save All 把其他修改带进来。

## 怎样分工

| 场景 | 推荐用法 | 做到哪里停 |
|---|---|---|
| 编辑器里跨多个资产的配置、需要找节点和连线的 UI | 交给 Skydive 操作，用户看最终布局 | 编译保存指定资产，列出配置值 |
| 第一次使用调试器、看不懂运行中的蓝图数据 | Skydive 指着屏幕演示，用户跟做 | 用户能独立定位到同一个变量或事件 |
| 已经熟悉的改标签、改数值、调整位置 | 用户操作 | 直接运行检查 |
| C++、日志、重复性测试、批量一致性检查 | Codex 或 Luna 处理 | 提供构建、测试或日志证据 |
| 操作手感、数值平衡和最终观感 | 用户操作 | 确认想保留的效果 |

## 12 月 26 日刷新前的安排

手动完成简单配置。以下按最多 60 分钟规划，实际按客户端剩余时间取舍。先准备好场景和需求再开监听。每项独立可做，优先保留一次自己动手的机会。

| 建议预留 | 练习 | 成功标准 |
|---|---|---|
| 20 分钟 | UE Sequencer 做一次环射施法动作 | 自己能加、改、移动关键帧，烘焙一段可预览的 Animation Sequence |
| 15 分钟 | 导航排障 | 能分清导航网格不通、未接管和移动目标无效 |
| 15 分钟 | 行为树和黑板 | 能选择运行实例，改一个键并观察分支改变 |
| 10 分钟 | 留给录制失败或技能排障；顺利时看一次 Insights | 能找到一次可复现操作对应的帧和耗时范围 |

如果还没开始正式敌人，可以在练习关卡演示导航。若 AI 基础尚未就绪，行为树时段换做下方 Niagara 小练习。若只剩 15 分钟，优先做一次关键帧练习。下一周期再使用实际敌人练行为树。

### 现在就能做的关键帧演示

```text
我在 UE 5.5 学习制作第一个游戏动作，请边做边讲。只在 /Game/GPlan/Practice 下创建新的练习资产和练习关卡，不修改现有地图、Lyra 原资产、骨架、ABP 或 C++。如果当前关卡有未保存修改，先停下让我处理。每次关键操作先指位置，做好一个例子后停下来让我重复，不要替我完成全部。

用现有 Manny 兼容的角色网格和 Sequencer，优先使用已有可用的 Control Rig，没有就用 FK Control Rig。选择自然站立或持枪待机姿势作为起点。做一段 30 fps、0.8 秒的原地环射施法动作。第 0 帧保持原姿势，第 6 帧胸部微收、手臂蓄力，第 10 帧挺胸、双臂外推，第 24 帧恢复。根骨不位移。先教我给一侧上臂打旋转关键帧、移动关键帧、播放预览，然后让我自己完成另一侧。最后演示只把这段动作烘焙成新的 Animation Sequence 并预览。若骨架或 Rig 不匹配，停在问题处指出原因，不要修改骨架。
```

### 导航和 AI 演示

```text
仅在独立练习地图演示，保留正式地图、角色和项目设置。放一个有碰撞的地面、一堵可以绕开的墙和 Nav Mesh Bounds Volume，演示 P 键显示导航、故意缩小再恢复覆盖范围。若已有可移动且由 AIController 控制的角色，演示一次绕墙 Move To，并指出如何检查控制器接管和目标落点。若没有，完成可视化练习就停止，不要替正式项目创建敌人架构。
```

```text
在已有行为树、黑板和运行中敌人的前提下，演示怎样选择具体 AI 调试实例、查看黑板目标键、当前节点、条件装饰器与 Move To 结果。让我亲手改变目标或进入感知范围，观察一次追击和一次失去目标时的分支切换。没有对应系统就停下，不临时改写生产逻辑。
```

### 有余量再做的演示

- Niagara：在练习目录新建单独的视觉特效，做一个不需要外部贴图的蓝色发光球，演示发射数量、生命周期、尺寸、颜色和附着。自己改一次半径。不要改子弹碰撞、伤害和正式弹丸蓝图。
- Unreal Insights：提前打开工具，录一段待机和一轮 24 发环射，演示选帧、定位 Game Thread、查找耗时最大的作用域。先学会读取数据，单次编辑器采样不作为性能结论。

## 按进度安排

1. **GAS-05**　下方配置可自己完成，也可作为本轮最后一项代做。以后优先保留时间给演示和排障。
2. **GAS-06**　出现界面异常时，演示选择正在运行的控件实例、给事件加断点和查看输入参数。冷却数值正确却不显示，再查可见性和父控件布局。没有问题就跳过。
3. **敌人与波次**　第一只敌人优先做演示。导航问题看可行走区域、AI Controller 和接管状态。若采用行为树，演示如何选中具体敌人并实时查看 Blackboard 键与当前分支。第二只同类敌人由用户复现。行为规则和计数交给 C++。
4. **菜单**　用已确认的 C++ 接口搭暂停、设置页和按钮事件。优先演示鼠标点不到按钮时怎样用 Widget Reflector 查遮挡和焦点。三视角恢复操作由用户验收。
5. **联网**　首次演示两人 PIE 设置和观察不同窗口的本地状态。收集日志、比对服务器与客户端事件由 Codex 完成。

## GAS-05 编辑器任务（仅在运行代码编译通过后发送）

以下参数是单机初测值。先保存手上的其他编辑工作并退出 PIE。如在场景里已经绑定 Left Shift，先另选空闲按键。

```text
请操作当前 UE 5.5 的 GPlan 编辑器。不要操作代码、Git、项目设置或地图。保留原有环射配置和控件。只编译、保存下面点名的资产。遇到同名资产先核对，已正确的跳过，有冲突时停下说明。

1. 在 /Game/GPlan/AbilitySystem/Effects 下创建两个 GameplayEffect 子类。Duration Policy 均为 Has Duration。通过 Components → Grant Tags to Target Actor → Add Tags → Added 分别授予一个标签，不能填在 Asset Tags。
   GE_Cooldown_Dodge 为 2 秒，仅授予 Cooldown.Dodge。
   GE_Invulnerable_Dodge 为 0.25 秒，仅授予 State.Invulnerable。
2. 在 /Game/GPlan/AbilitySystem/Abilities 创建继承 GPGA_Dodge 的 GA_Dodge。Cooldown Gameplay Effect Class 选 GE_Cooldown_Dodge，Invulnerability Effect Class 选 GE_Invulnerable_Dodge。Dodge Distance 600，关闭 Use Animation Duration，Dodge Duration 0.75。Dodge Speed Curve 选同目录的 Curve_DodgeSpeed。不要写 Activate Ability 蓝图。
   在 GA_Dodge 的 Dodge / Animation 里，将 Dash Forward、Dash Backward、Dash Left、Dash Right 分别设置为 /Game/Characters/Heroes/Mannequin/Animations/Actions 下对应的 MM_Dash_Forward、MM_Dash_Backward、MM_Dash_Left、MM_Dash_Right 动画序列。不要选 AM_ 开头的 Montage 或 LoadingScreen 版本。Dodge Slot 使用 FullBody。若找不到匹配项，留空并记录，不改骨架或动画蓝图。
3. 在 /Game/GPlan/Input/Actions 建布尔型 IA_Dodge。在 IMC_Default 增加 Left Shift，若已被占用就报告冲突，不替换已有映射。在 BP_GPPlayerController 的 Dodge Action 指定 IA_Dodge。在 BP_GPPlayerCharacter 的 Startup Abilities 末尾追加一次 GA_Dodge，保留 GA_RadialBurst。
4. 在 /Game/GPlan/UI/WBP_SkillBar 里复制现有环射冷却控件实例，放到旁边，只有新实例的 Cooldown Tag 改成 Cooldown.Dodge。保留原实例的 Cooldown.RadialBurst。不要改 WBP_SkillCooldown 类默认值和事件图。
5. 列出已保存的资产、两个 GE 标签和时长、按键及两个控件实例的标签。不要开始 PIE，交还鼠标。
```

## 冷却异常时的演示任务

```text
只演示，不修改资产或保存。请在我打开的 GPlan 编辑器中帮我选中 PIE 正在使用的 WBP_SkillCooldown 实例，指出如何用 Cooldown Tag 区分环射和闪避。在 On Cooldown Updated 事件处演示一次蓝图断点，让我按技能键，观察 Remaining Seconds 和 Remaining Fraction。说明怎样判断是数据没有传入，还是进度条没有更新。完成后移除本次新增的断点并恢复运行。找不到实例时请停下来指出卡在哪一步。
```
