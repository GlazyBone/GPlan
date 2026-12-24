// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 即时命中的实际接触类型。命中部位描述射线碰到了什么，实际扣血仍由 GAS 决定。 */
enum class EGPShotImpactType : uint8
{
	Surface,
	EnemyBody,
	EnemyHead
};

/**
 * 一颗弹片的可见落点，只复制本地表现所需的世界坐标、表面朝向和类型。
 * 目标可能在伤害回调中死亡或被移除，显示短暂反馈时不再访问原 Actor 和组件。
 * 没有阻挡的射线不产生记录，不能把射程终点当成墙面。
 */
struct FGPShotImpact
{
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::ZeroVector;
	EGPShotImpactType Type = EGPShotImpactType::Surface;
};
