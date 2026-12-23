// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPWeaponTypes.generated.h"

class AGPWeaponBase;

/** 一种枪型最多持有一把。未持有时不创建对应槽位。 */
UENUM(BlueprintType)
enum class EGPWeaponType : uint8
{
	Pistol,
	Rifle,
	Shotgun
};

/** 等待技能期间不计时，也不转移弹药。 */
UENUM(BlueprintType)
enum class EGPReloadState : uint8
{
	Idle,
	Waiting,
	Reloading
};

/** 随角色持有的武器数据。切枪时只替换手上的 Actor，保留槽位。 */
USTRUCT()
struct FGPWeaponSlot
{
	GENERATED_BODY()

	/** 枪型与基础容量取自此类的默认对象。 */
	UPROPERTY()
	TSubclassOf<AGPWeaponBase> WeaponClass;

	/** 弹匣剩余发数，换枪保留。 */
	UPROPERTY()
	int32 MagazineAmmo = 0;

	/** 弹匣外的有限备弹。手枪不消耗备弹，不使用负数标记无限。 */
	UPROPERTY()
	int32 ReserveAmmo = 0;
};

/** 仅包含持有数据，空快照也可以是有效的检查点。 */
USTRUCT()
struct FGPWeaponSnapshot
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<EGPWeaponType, FGPWeaponSlot> Slots;

	UPROPERTY()
	bool bHasEquipped = false;

	UPROPERTY()
	EGPWeaponType EquippedType = EGPWeaponType::Pistol;
};
