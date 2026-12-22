// Copyright GPlan Project. All Rights Reserved.

#include "AbilitySystem/GPGA_Dodge.h"
#include "AbilitySystem/GPDodgeMotion.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimSequence.h"
#include "Characters/GPPlayerCharacter.h"
#include "Framework/GPPlayerController.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameplayEffect.h"
#include "GPlan.h"

UGPGA_Dodge::UGPGA_Dodge(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	// 当前校验、位移和无敌都依赖权威端。避免预测端因没有 GameMode 立即取消同一次闪避。
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(GPGameplayTags::Ability_Dodge));
	ActivationBlockedTags.AddTag(GPGameplayTags::State_Dead);
	ActivationOwnedTags.AddTag(GPGameplayTags::State_Dodging);
	ActivationOwnedTags.AddTag(GPGameplayTags::State_BlockWeaponFire);
}

void UGPGA_Dodge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AGPPlayerCharacter* Character = ActorInfo ? Cast<AGPPlayerCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	AGPPlayerController* PlayerController = Character ? Cast<AGPPlayerController>(Character->GetController()) : nullptr;
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	AGPGameMode* GameMode = Character && Character->GetWorld() ? Character->GetWorld()->GetAuthGameMode<AGPGameMode>() : nullptr;

	// 方向只在激活时采样一次，避免闪避过程中输入变化改变轨迹。
	const FVector DodgeDirection = PlayerController ? PlayerController->GetDodgeDirection() : FVector::ZeroVector;
	UAnimSequence* Sequence = Character ? SelectDodgeAnimation(Character->GetActorQuat().UnrotateVector(DodgeDirection)) : nullptr;
	const float Duration = bUseAnimationDuration && Sequence ? Sequence->GetPlayLength() / Sequence->RateScale : DodgeDuration;
	const float MeanSpeed = GPDodgeMotion::GetMeanSpeedMultiplier(DodgeSpeedCurve);
	UCurveFloat* SpeedCurve = MeanSpeed > KINDA_SMALL_NUMBER ? DodgeSpeedCurve.Get() : nullptr;
	const float DodgeSpeed = GPDodgeMotion::GetSpeed(DodgeDistance, Duration) / (SpeedCurve ? MeanSpeed : 1.f);
	const UGameplayEffect* EffectDefault = InvulnerabilityEffectClass ? InvulnerabilityEffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
	const UGameplayEffect* CooldownDefault = GetCooldownGameplayEffect();
	const float AbilityLevel = ActorInfo ? GetAbilityLevel(Handle, ActorInfo) : 0.0f;
	float InvulnerabilityDuration = 0.0f;
	float CooldownDuration = 0.0f;
	const bool bValidInvulnerabilityDuration = EffectDefault && EffectDefault->DurationMagnitude.GetStaticMagnitudeIfPossible(AbilityLevel, InvulnerabilityDuration);
	const bool bValidCooldownDuration = CooldownDefault && CooldownDefault->DurationMagnitude.GetStaticMagnitudeIfPossible(AbilityLevel, CooldownDuration);
	const bool bValid = Character && ASC && ASC->GetAvatarActor() == Character && Character->HasAuthority() && GameMode
		&& !Character->IsDead()
		&& Movement && ActorInfo->MovementComponent.Get() == Movement && Movement->MovementMode != MOVE_None
		&& !DodgeDirection.ContainsNaN() && !DodgeDirection.IsNearlyZero() && FMath::IsFinite(DodgeSpeed) && DodgeSpeed > 0.f
		&& EffectDefault && EffectDefault->DurationPolicy == EGameplayEffectDurationType::HasDuration
		&& EffectDefault->GetGrantedTags().HasTagExact(GPGameplayTags::State_Invulnerable)
		&& bValidInvulnerabilityDuration && FMath::IsFinite(InvulnerabilityDuration) && InvulnerabilityDuration > 0.0f
		&& CooldownDefault && CooldownDefault->DurationPolicy == EGameplayEffectDurationType::HasDuration
		&& CooldownDefault->GetGrantedTags().HasTagExact(GPGameplayTags::Cooldown_Dodge)
		&& bValidCooldownDuration && FMath::IsFinite(CooldownDuration) && CooldownDuration > 0.0f;
	if (!bValid)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 闪避参数或状态无效，请检查移动组件、无敌和冷却 GE 的标签及时长：%s / %s"),
			*GetNameSafe(Character), *GetNameSafe(EffectDefault), *GetNameSafe(CooldownDefault));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (GameMode->IsMatchEnded() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	BoundGameMode = GameMode;
	GameMode->OnMatchEnded.AddUniqueDynamic(this, &UGPGA_Dodge::OnMatchEnded);

	FGameplayEffectSpecHandle EffectSpec = ASC->MakeOutgoingSpec(InvulnerabilityEffectClass, AbilityLevel, ASC->MakeEffectContext());
	if (!EffectSpec.IsValid())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	InvulnerabilityHandle = ASC->ApplyGameplayEffectSpecToSelf(*EffectSpec.Data.Get());
	if (!InvulnerabilityHandle.IsValid())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 仅覆盖水平速度。跳跃和下落全程交由 CharacterMovement 计算。
	static const FName MotionName(TEXT("DodgeRootMotion"));
	UAbilityTask_ApplyRootMotionConstantForce* MoveTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, MotionName, DodgeDirection, DodgeSpeed, Duration, false, SpeedCurve,
		ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity, FVector::ZeroVector, 0.0f, true);
	if (!MoveTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	// ConstantForce 默认走完整个末帧。动画时长不能整除帧长时只走剩余时间。
	if (TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSource(MotionName))
	{
		Source->Settings.UnSetFlag(ERootMotionSourceSettingsFlags::DisablePartialEndTick);
	}
	DodgeMovement = Movement;
	// 保留胶囊阻挡和滑墙，不让高速位移对模拟物理的碰撞体施加推力。
	bRestorePhysicsInteraction = Movement->bEnablePhysicsInteraction;
	Movement->bEnablePhysicsInteraction = false;
	MoveTask->OnFinish.AddDynamic(this, &UGPGA_Dodge::OnDodgeFinished);
	MoveTask->ReadyForActivation();
	// 移动时长与观察者视角无关，各端只决定是否播放表现。
	if (IsActive() && Sequence) { Character->MulticastDodgeAnimation(Sequence, DodgeSlot, Duration); }
}

UAnimSequence* UGPGA_Dodge::SelectDodgeAnimation(const FVector& LocalDirection) const
{
	if (DodgeSlot.IsNone()) { return nullptr; }

	UAnimSequence* Sequence = nullptr;
	switch (GPDodgeMotion::SelectAnimation(LocalDirection))
	{
	case GPDodgeMotion::EDirection::Forward:  Sequence = DashForward; break;
	case GPDodgeMotion::EDirection::Backward: Sequence = DashBackward; break;
	case GPDodgeMotion::EDirection::Left:     Sequence = DashLeft; break;
	case GPDodgeMotion::EDirection::Right:    Sequence = DashRight; break;
	}
	if (!Sequence) { return nullptr; }
	if (Sequence->HasRootMotion() || !FMath::IsFinite(Sequence->RateScale) || Sequence->RateScale <= 0.f || Sequence->GetPlayLength() <= 0.f)
	{
		UE_LOG(LogGP, Warning, TEXT("跳过闪避动画 %s，请使用关闭根运动的正速原地序列"), *GetNameSafe(Sequence));
		return nullptr;
	}
	return Sequence;
}

void UGPGA_Dodge::OnDodgeFinished()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGPGA_Dodge::OnMatchEnded(bool bWon, int32 FinalKills)
{
	if (IsActive())
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
	}
}

void UGPGA_Dodge::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (BoundGameMode.IsValid())
	{
		BoundGameMode->OnMatchEnded.RemoveDynamic(this, &UGPGA_Dodge::OnMatchEnded);
	}
	BoundGameMode.Reset();
	// 结束时只收住本次冲刺的水平速度，保留上升或下落速度。
	if (UCharacterMovementComponent* Movement = DodgeMovement.Get())
	{
		Movement->Velocity.X = 0.f;
		Movement->Velocity.Y = 0.f;
		Movement->bEnablePhysicsInteraction = bRestorePhysicsInteraction;
		if (bWasCancelled)
		{
			if (AGPPlayerCharacter* Character = Cast<AGPPlayerCharacter>(Movement->GetOwner()))
			{
				Character->MulticastDodgeAnimation(nullptr, NAME_None, 0.f);
			}
		}
	}
	DodgeMovement.Reset();
	if (ActorInfo)
	{
		if (UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get(); ASC && InvulnerabilityHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(InvulnerabilityHandle);
		}
	}
	InvulnerabilityHandle = FActiveGameplayEffectHandle();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
