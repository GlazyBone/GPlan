// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GPGA_Dodge.generated.h"

class UGameplayEffect;
class AGPGameMode;
class UAnimSequence;
class UCharacterMovementComponent;
class UCurveFloat;

/** 闪避，由技能蓝图配置冷却和玩法参数。 */
UCLASS(Abstract, Blueprintable)
class GPLAN_API UGPGA_Dodge : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGPGA_Dodge(const FObjectInitializer& ObjectInitializer);

protected:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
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
	float DodgeDistance = 600.0f;

	/** 横轴为闪避进度 0～1，纵轴为非负速度倍率。按面积归一化，空曲线回退匀速。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	TObjectPtr<UCurveFloat> DodgeSpeedCurve;

	/** 按所选方向动画的原速时长移动。无敌时长仍由独立 GE 配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge")
	bool bUseAnimationDuration = true;

	/** 关闭动画同步或没有可用动画时的位移时长（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "0.01"))
	float DodgeDuration = 0.5f;

	/** 地面正常结束时按当前移动输入衔接的跑速比例。0 从静止起步，1 直接接回普通跑速。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dodge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeExitSpeedRatio = 0.f;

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
	bool HasValidDodgeEffects(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const;
	UAnimSequence* SelectDodgeAnimation(const FVector& LocalDirection) const;
	TWeakObjectPtr<UCharacterMovementComponent> DodgeMovement;
	bool bRestorePhysicsInteraction = false;

	/** 只移除本次闪避施加的无敌，避免打断其他来源的保护。 */
	FActiveGameplayEffectHandle InvulnerabilityHandle;
	TWeakObjectPtr<AGPGameMode> BoundGameMode;
};
