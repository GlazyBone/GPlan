// Copyright GPlan Project. All Rights Reserved.

#include "AbilitySystem/GPGA_RadialBurst.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Characters/GPCharacterBase.h"
#include "Characters/GPPlayerCharacter.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPProjectile.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPPlayerState.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "GPlan.h"

UGPGA_RadialBurst::UGPGA_RadialBurst(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	SetAssetTags(FGameplayTagContainer(GPGameplayTags::Ability_RadialBurst));
	ActivationBlockedTags.AddTag(GPGameplayTags::State_Dead);
	ActivationOwnedTags.AddTag(GPGameplayTags::State_RadialBursting);
	ActivationOwnedTags.AddTag(GPGameplayTags::State_BlockWeaponReload);
}

bool UGPGA_RadialBurst::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const AGPPlayerState* State = ActorInfo ? Cast<AGPPlayerState>(ActorInfo->OwnerActor.Get()) : nullptr;
	if (!State || !State->CanUseRadialBurst()) { return false; }
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags)) { return false; }
	// 无效配置不能短暂授予占手标签，否则会打断正在进行的换弹。
	if (!BurstProjectileClass || !FMath::IsFinite(BurstDamage) || BurstDamage < 0.0f)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 环射弹丸类或伤害配置无效"), *GetNameSafe(this));
		return false;
	}
	const AGPPlayerCharacter* Character = Cast<AGPPlayerCharacter>(ActorInfo->AvatarActor.Get());
	const AGPGameMode* Mode = Character && Character->GetWorld() ? Character->GetWorld()->GetAuthGameMode<AGPGameMode>() : nullptr;
	return Character && Character->HasAuthority() && !Character->IsDead() && (!Mode || !Mode->IsMatchEnded())
		&& ProjectileCount > 0 && FMath::IsFinite(SpawnRadius) && SpawnRadius >= 0.f;
}

FVector UGPGA_RadialBurst::GetProjectileDirection(int32 Index, int32 Count)
{
	const float Angle = 2.0f * PI * static_cast<float>(Index) / static_cast<float>(Count);
	return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
}

void UGPGA_RadialBurst::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	AGPPlayerCharacter* Character = ActorInfo ? Cast<AGPPlayerCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	UGPWeaponComponent* WeaponComponent = Character ? Character->FindComponentByClass<UGPWeaponComponent>() : nullptr;
	AGPWeaponBase* Weapon = WeaponComponent ? WeaponComponent->GetCurrentWeapon() : nullptr;
	const bool bValid = Character && ASC && ASC->GetAvatarActor() == Character && Character->HasAuthority()
		&& !Character->IsDead() && ProjectileCount > 0 && FMath::IsFinite(SpawnRadius) && SpawnRadius >= 0.0f;
	AGPGameMode* GameMode = Character && Character->GetWorld() ? Character->GetWorld()->GetAuthGameMode<AGPGameMode>() : nullptr;
	if (!bValid || (GameMode && GameMode->IsMatchEnded()) || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const FVector Center = Character->GetActorLocation();
	int32 SpawnedCount = 0;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GPRadialBurstSpawn), false);
	QueryParams.AddIgnoredActor(Character);
	if (IsValid(Weapon)) { QueryParams.AddIgnoredActor(Weapon); }
	// 只在环射出生点查询中排除在途弹丸，仍检查弹丸后面的墙体。
	FCollisionResponseParams SpawnResponses;
	SpawnResponses.CollisionResponse.SetResponse(ECC_GameTraceChannel2, ECR_Ignore); // PlayerProjectile
	SpawnResponses.CollisionResponse.SetResponse(ECC_GameTraceChannel3, ECR_Ignore); // EnemyProjectile
	for (int32 Index = 0; Index < ProjectileCount; ++Index)
	{
		const FVector Direction = GetProjectileDirection(Index, ProjectileCount);
		const FVector SpawnLocation = Center + Direction * SpawnRadius;
		FHitResult Obstruction;
		if (SpawnRadius > KINDA_SMALL_NUMBER && Character->GetWorld()->LineTraceSingleByChannel(
			Obstruction, Center, SpawnLocation, ECC_Visibility, QueryParams, SpawnResponses))
		{
			continue;
		}
		if (AGPProjectile::SpawnProjectile(Character->GetWorld(), BurstProjectileClass, SpawnLocation,
			Direction, BurstDamage, Character, Character))
		{
			++SpawnedCount;
		}
	}

	if (SpawnedCount > 0)
	{
		OnBurstFired(Center);
		if (!IsActive()) { return; }

		// 保留 State.RadialBursting 到施法结束。被取消时 GAS 一并清理等待任务。
		if (CastDuration > 0.f && FMath::IsFinite(CastDuration))
		{
			if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, CastDuration))
			{
				WaitTask->OnFinish.AddDynamic(this, &UGPGA_RadialBurst::OnBurstFinished);
				WaitTask->ReadyForActivation();
				return;
			}
		}
		OnBurstFinished();
	}
	else
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 环射没有成功生成弹丸"), *GetNameSafe(Character));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
}

void UGPGA_RadialBurst::OnBurstFinished()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}
