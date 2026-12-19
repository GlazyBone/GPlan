// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GPGA_RadialBurst.generated.h"

/** 环形弹幕，由技能蓝图配置冷却和玩法参数。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPGA_RadialBurst : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGPGA_RadialBurst(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** 一轮内均匀分布的弹丸数量 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "1"))
	int32 ProjectileCount = 24;

	/** 弹丸生成点到角色中心的水平距离，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "0.0", Units = "cm"))
	float SpawnRadius = 60.0f;

	/** 一轮至少成功生成一颗弹丸后调用一次，供蓝图播放中心特效和音效。 */
	UFUNCTION(BlueprintImplementableEvent, BlueprintCosmetic, Category = "RadialBurst")
	void OnBurstFired(FVector BurstCenter);
};
