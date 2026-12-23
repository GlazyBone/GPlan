# GPlan

**简体中文** · [English](README.en.md)

**一款用 Unreal Engine 5.5 和 C++ 开发的多视角科幻射击游戏。**

一次看似简单的机器人清理任务，把一名改造雇佣兵带入实验室深处。关卡围绕三种观察方式设计。第一人称用于精准瞄准，第三人称方便观察墙角，俯视角帮助玩家在多面受敌时判断突围方向。

> **当前为源码展示版。** 公开仓库不包含关卡、蓝图、模型、动画或 UI 资产，无法直接运行完整游戏。独立试玩包尚未发布，发布后会在这里提供下载链接。

## 当前进展

- **已在编辑器试玩**　同一角色切换三种视角，使用枪械、环射和闪避对抗会感知、追击和射击的敌人。独立波次关卡支持胜负结算与重开。
- **已通过代码测试**　按顺序触发区域战斗，区内支持多波敌人。双区域流程已通过自动化测试，实际战役地图还在制作中。
- **后续计划**　加入检查点、剧情解锁、武器拾取、配件背包和 Boss 战，先完成单人流程，再扩展到最多四人合作。

## 源码导览

| 关注点 | 实现方式 | 代码入口 |
|---|---|---|
| 三种视角如何共用武器 | 角色提供瞄准点，武器从实际枪口计算射向。俯视角水平射击，处理鼠标靠近角色时的反向发射问题 | [角色与相机](Source/GPlan/Characters/GPPlayerCharacter.cpp) · [武器](Source/GPlan/Combat/GPWeaponBase.cpp) |
| 伤害如何结算 | 弹丸命中时以 SetByCaller 写入 `Data.Damage`，由 Gameplay Ability System（GAS）统一处理属性变化 | [命中](Source/GPlan/Combat/GPProjectile.cpp) · [属性集](Source/GPlan/AbilitySystem/GPAttributeSet.cpp) |
| 技能如何影响战斗 | 闪避使用根运动和速度曲线，环射沿角色周围发射弹丸，两项技能各自管理冷却 | [闪避](Source/GPlan/AbilitySystem/GPGA_Dodge.cpp) · [环射](Source/GPlan/AbilitySystem/GPGA_RadialBurst.cpp) |
| 敌人何时开火 | AI 控制器根据感知更新黑板，行为树任务调用开火逻辑，射击前检查目标和遮挡 | [AI 控制器](Source/GPlan/AI/GPEnemyAIController.cpp) · [开火任务](Source/GPlan/AI/GPBTTask_FireAtTarget.cpp) |
| 清场后如何推进 | 战役导演监听区域入口，波次导演维护生成节奏和存活名单，GameMode 统计有效击杀并决定胜负 | [区域](Source/GPlan/Framework/GPCampaignDirector.cpp) · [波次](Source/GPlan/Framework/GPWaveDirector.cpp) · [结算](Source/GPlan/Framework/GPGameMode.cpp) |

## 一个可追踪的测试场景

[双区域自动化测试](Source/GPlan/Tests/GPCampaignTest.cpp)验证了一个容易出错的边界。提前进入 B 区不会刷怪。清完 A 区的两名敌人后，玩家必须重新进入 B 区才会触发下一场战斗。即使累计击杀达到旧关卡的五杀胜利条件，战役也要等到第六名敌人死亡才结算。

更多用例见 [C++ 自动化测试目录](Source/GPlan/Tests)。编译、自动化与编辑器试玩均在包含资产的完整工程中进行。
