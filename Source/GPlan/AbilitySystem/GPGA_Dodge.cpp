// Copyright GPlan Project. All Rights Reserved.

#include "AbilitySystem/GPGA_Dodge.h"
#include "AbilitySystem/GPDodgeMotion.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Characters/GPPlayerCharacter.h"
#include "Framework/GPPlayerController.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "GPlan.h"

UGPGA_Dodge::UGPGA_Dodge(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	SetAssetTags(FGameplayTagContainer(GPGameplayTags::Ability_Dodge));
	ActivationBlockedTags.AddTag(GPGameplayTags::State_Dead);
	ActivationOwnedTags.AddTag(GPGameplayTags::State_Dodging);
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
	const float DodgeSpeed = GPDodgeMotion::GetSpeed(DodgeDistance, DodgeDuration);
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
		&& !DodgeDirection.ContainsNaN() && !DodgeDirection.IsNearlyZero() && DodgeSpeed > 0.f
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

	UAbilityTask_ApplyRootMotionConstantForce* MoveTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, FName(TEXT("DodgeRootMotion")), DodgeDirection, DodgeSpeed, DodgeDuration, false, nullptr,
		ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, false);
	if (!MoveTask)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	MoveTask->OnFinish.AddDynamic(this, &UGPGA_Dodge::OnDodgeFinished);
	MoveTask->ReadyForActivation();
	if (IsActive()) { PlayDodgeAnimation(Character, DodgeDirection); }
}

void UGPGA_Dodge::PlayDodgeAnimation(AGPPlayerCharacter* Character, const FVector& WorldDirection)
{
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!AnimInstance || DodgeSlot.IsNone()) { return; }

	UAnimSequence* Sequence = nullptr;
	switch (GPDodgeMotion::SelectAnimation(Character->GetActorQuat().UnrotateVector(WorldDirection)))
	{
	case GPDodgeMotion::EDirection::Forward:  Sequence = DashForward; break;
	case GPDodgeMotion::EDirection::Backward: Sequence = DashBackward; break;
	case GPDodgeMotion::EDirection::Left:     Sequence = DashLeft; break;
	case GPDodgeMotion::EDirection::Right:    Sequence = DashRight; break;
	}
	if (!Sequence) { return; }
	if (Sequence->HasRootMotion() || Sequence->RateScale <= 0.f || Sequence->GetPlayLength() <= 0.f)
	{
		UE_LOG(LogGP, Warning, TEXT("跳过闪避动画 %s，请使用关闭根运动的正速原地序列"), *GetNameSafe(Sequence));
		return;
	}

	const float BlendTime = FMath::Min(0.06f, DodgeDuration * 0.2f);
	const float PlayRate = Sequence->GetPlayLength() / (DodgeDuration * Sequence->RateScale);
	UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, DodgeSlot, BlendTime, BlendTime);
	if (Montage && AnimInstance->Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
	{
		DodgeAnimInstance = AnimInstance;
		DodgeMontage = Montage;
	}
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
	if (bWasCancelled && DodgeAnimInstance.IsValid() && DodgeMontage.IsValid())
	{
		DodgeAnimInstance->Montage_Stop(0.05f, DodgeMontage.Get());
	}
	DodgeAnimInstance.Reset();
	DodgeMontage.Reset();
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
