// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"

class ACharacter;

/** 枪管短段或枪口射线的首个命中。没有命中时 End 是射程末端。 */
struct FGPWeaponTraceResult
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FHitResult Hit;
	/** 仅表示枪管短段被场景遮挡，贴身命中敌人时为 false。 */
	bool bBarrelBlocked = false;
};

/** 一发共享的准星选点、中心射向与枪管短段结果；弹片只在此基础上各自查询枪口射线。 */
struct FGPWeaponShotContext
{
	FVector Muzzle = FVector::ZeroVector;
	FVector AimPoint = FVector::ZeroVector;
	FVector BarrelStart = FVector::ZeroVector;
	FVector CenterDirection = FVector::ZeroVector;
	FHitResult BarrelHit;
	bool bBarrelBlocked = false;
	bool bDebug = false;
};

namespace GPWeaponTrace
{
	/** 对应 DefaultEngine.ini 的 GPWeaponHit，仅用于命中部位查询。 */
	inline constexpr ECollisionChannel HitChannel = ECC_GameTraceChannel4;
	inline const FName HeadBone(TEXT("head"));

	/** 在蓝图组件配置生效后启用真实部位查询，缺少可查询物理体时使用胶囊。 */
	void ConfigureTarget(ACharacter& Target);

	bool IntersectAimPlane(const FVector& Origin, const FVector& Direction, double Height, FVector& OutPoint);
	FVector GetHorizontalShotDirection(const FVector& CharacterLocation, const FVector& Forward,
		const FVector& Muzzle, const FVector& AimPoint);
	/** 圆锥内均匀立体角采样；俯视角改为世界 Z 偏航，保持弹片水平。 */
	FVector MakeSpreadDirection(const FVector& CenterDirection, float HalfAngleRadians, bool bTopDown, FRandomStream& Random);
	/** 每发只执行一次：读取中心射向并查询身体至枪口短段。 */
	bool PrepareShot(const ACharacter& Shooter, const AActor& Weapon, const FVector& Muzzle, double Range,
		const FVector& ViewOrigin, const FVector& ViewDirection, bool bTopDown, FGPWeaponShotContext& OutContext,
		bool bDebug = false);
	/** 对单颗弹片从枪口检查场景与部位的最近阻挡；调用前已完成 PrepareShot。 */
	void TracePellet(const ACharacter& Shooter, const AActor& Weapon, const FGPWeaponShotContext& Context,
		const FVector& Direction, double Range, FGPWeaponTraceResult& OutResult);

	/** 相机或鼠标只用于求射向。枪管短段未命中时才从枪口继续查询。 */
	bool TraceShot(const ACharacter& Shooter, const AActor& Weapon, const FVector& Muzzle, double Range,
		const FVector& ViewOrigin, const FVector& ViewDirection, bool bTopDown, bool bDebug,
		FGPWeaponTraceResult& OutResult);
}
