// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCampaignProgress.generated.h"

/** 玩家可用的相机模式。 */
UENUM(BlueprintType)
enum class EGPCameraMode : uint8
{
	FirstPerson,
	ThirdPerson,
	TopDown
};

/** 单个区域首次进入时新增的权限。累计结果由玩家状态持有，不随 Pawn 销毁。 */
USTRUCT(BlueprintType)
struct GPLAN_API FGPCampaignUnlocks
{
	GENERATED_BODY()

	/** 允许在第一、第三人称之间切换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlocks")
	bool bThirdPerson = false;

	/** 允许激活环射。闪避始终可用。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlocks")
	bool bRadialBurst = false;

	/** 允许切换至俯视角。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unlocks")
	bool bTopDown = false;
};

/** 当局单人检查点。AreaId 为空时尚未进入首区，不保存任何场景对象。 */
struct GPLAN_API FGPCampaignCheckpoint
{
	FName AreaId = NAME_None;
	FTransform RespawnTransform = FTransform::Identity;
	/** 进入本区域前已经结算的击杀数，重试时撤销本次失败尝试的击杀。 */
	int32 EntryKills = 0;
};
