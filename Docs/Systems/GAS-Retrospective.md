# GPlan 伤害与死亡迁移复盘

## 为什么迁移

早期 Dummy 在 `UGPHealthComponent` 中订阅 `OnTakeAnyDamage`，自行维护 CurrentHP 和死亡事件。引入环射、闪避无敌和玩家血条后，如果每种攻击各自判断无敌、扣血和通知 UI，普通子弹和技能容易出现不同结果。迁移目标是让所有伤害共用结算入口，同时保留原有武器射速、枪口与输入行为。

## 一次命中怎样完成

1. [武器](../../Source/GPlan/Combat/GPWeaponBase.cpp)与环射共用弹丸生成入口。普通射击仍由 Timer 控制射速。延迟生成允许在 BeginPlay 前设置本次伤害。
2. [弹丸](../../Source/GPlan/Combat/GPProjectile.cpp)在权威端处理有效命中，过滤发射者、重复碰撞和不适用的目标。来源 ASC 构造一次 GE Spec，上下文记录发射 Pawn、弹丸和命中信息。`GE_Damage` 定义如何修改属性，`Data.Damage` 通过 SetByCaller 携带本次伤害，普通射击与环射不必各做一份扣血规则。
3. [属性集](../../Source/GPlan/AbilitySystem/GPAttributeSet.cpp)读出临时 Damage 后立即清零，再判断非正值、无敌和死亡状态。有效伤害只写 GAS 的 HP。MaxHP 降低时压低超限的 HP，提高时不自动回血。血条先读当前值，再监听角色转发的属性变化。
4. 玩家 ASC 归 PlayerState，换 Pawn 时重新指定 Avatar 并解绑旧回调。Dummy 的 ASC 与属性集跟随角色销毁。旧组件仍以原名存在，构造时关闭 AnyDamage 订阅，保留已有蓝图的子对象引用。移除前需单独检查资产依赖。

## 同一帧为什么只记一次

弹丸的 `bHasResolvedHit` 只管这一颗。两颗不同弹丸同帧命中时，[角色](../../Source/GPlan/Characters/GPCharacterBase.cpp)先置 `bIsDead`，再执行死亡处理和广播，避免回调重入。死亡取消技能并加 `State.Dead`。Dummy 在权威端上报一次击杀。GameMode 用 `bMatchEnded` 冻结首个有效终局结果，不负责逐个敌人去重。三个保护各有不同的作用范围。

即时 GE 会在应用调用返回前触发死亡。因此日志中击杀可能先于最后一条弹丸伤害记录出现。判断是否重复扣血，应对照 HP、死亡标签与击杀数。

## 排查实例：最后一只靶子死亡后没有结算界面

胜利后既不显示界面，按 Enter 也不重开。两个入口都依赖本地控制器收到结算通知。沿 `FinishMatch → OnMatchEnded → HandleMatchEnded → ShowMatchResult` 排查，发现控制器回调缺少 `UFUNCTION()`，动态委托绑定失败。补齐[反射声明](../../Source/GPlan/Framework/GPPlayerController.h)，保留唯一绑定和退出时解绑，重新运行 UHT 并完整构建。

无界面复测确认局内 Enter 不重载，胜负结算后可重载。用户在 PIE 确认胜利界面、点击和 Enter 重开。这里必须保留控制器处理结算输入的能力，角色死亡时应停止战斗行为。详见[验收记录](../Tests/Combat.md)。联机结果同步仍待后续验证。
