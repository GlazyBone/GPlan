// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GPGA_Dodge.generated.h"

class UGameplayEffect;
class AGPGameMode;
class AGPPlayerCharacter;
class UAnimInstance;
class UAnimMontage;
class UAnimSequence;

/** 闪避，由技能蓝图配置冷却和玩法参数。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPGA_Dodge : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGPGA_Dodge(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UFUNCTION()
	void OnDodgeFinished();

	UFUNCTION()
	void OnMatchEnded(bool bWon, int32 FinalKills);

	/** 闪避距离（厘米） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "1.0"))
	float DodgeDistance = 450.0f;

	/** 位移时长（秒），无敌时长单独由 GE 配置 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "0.01"))
	float DodgeDuration = 0.5f;

	/** 仅在无敌窗口内授予 State.Invulnerable */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TSubclassOf<UGameplayEffect> InvulnerabilityEffectClass;

	/** 可选的原地动作，使用动画蓝图中的全身 Slot。位移仅由 Root Motion 任务负责。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|Animation")
	FName DodgeSlot = TEXT("FullBody");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|Animation")
	TObjectPtr<UAnimSequence> DashForward;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|Animation")
	TObjectPtr<UAnimSequence> DashBackward;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|Animation")
	TObjectPtr<UAnimSequence> DashLeft;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge|Animation")
	TObjectPtr<UAnimSequence> DashRight;

private:
	void PlayDodgeAnimation(AGPPlayerCharacter* Character, const FVector& WorldDirection);

	/** 取消时只停止本次创建的动态蒙太奇。 */
	TWeakObjectPtr<UAnimInstance> DodgeAnimInstance;
	TWeakObjectPtr<UAnimMontage> DodgeMontage;

	/** 只移除本次闪避施加的无敌，避免打断其他来源的保护。 */
	FActiveGameplayEffectHandle InvulnerabilityHandle;
	TWeakObjectPtr<AGPGameMode> BoundGameMode;
};
