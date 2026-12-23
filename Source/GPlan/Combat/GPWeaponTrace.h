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

	/** 相机或鼠标只用于求射向。枪管短段未命中时才从枪口继续查询。 */
	bool TraceShot(const ACharacter& Shooter, const AActor& Weapon, const FVector& Muzzle, double Range,
		const FVector& ViewOrigin, const FVector& ViewDirection, bool bTopDown, bool bDebug,
		FGPWeaponTraceResult& OutResult);
}
