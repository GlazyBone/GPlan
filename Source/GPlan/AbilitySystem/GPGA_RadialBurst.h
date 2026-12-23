// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GPGA_RadialBurst.generated.h"

class AGPProjectile;

/** 环形弹幕，由技能蓝图配置冷却和玩法参数。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPGA_RadialBurst : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGPGA_RadialBurst(const FObjectInitializer& ObjectInitializer);

	/** 从世界 +X 向 +Y 均分水平圆周。调用方保证 0 <= Index < Count。 */
	static FVector GetProjectileDirection(int32 Index, int32 Count);

protected:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** 环射专用弹丸，初期可指定现有玩家弹丸蓝图。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst")
	TSubclassOf<AGPProjectile> BurstProjectileClass;

	/** 每颗环射弹丸的基础伤害，单位 HP。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "0.0"))
	float BurstDamage = 25.0f;

	/** 一轮内均匀分布的弹丸数量 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "1"))
	int32 ProjectileCount = 24;

	/** 弹丸生成点到角色中心的水平距离，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "0.0", Units = "cm"))
	float SpawnRadius = 60.0f;

	/** 出弹后的施法时长（秒），供左手动作使用，期间允许普通射击。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RadialBurst", meta = (ClampMin = "0.0"))
	float CastDuration = 1.0f;

	/** 一轮至少成功生成一颗弹丸后调用一次，供蓝图播放中心特效和音效。 */
	UFUNCTION(BlueprintImplementableEvent, BlueprintCosmetic, Category = "RadialBurst")
	void OnBurstFired(FVector BurstCenter);

private:
	UFUNCTION()
	void OnBurstFinished();
};
