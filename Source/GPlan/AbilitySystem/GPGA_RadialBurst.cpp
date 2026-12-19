// Copyright GPlan Project. All Rights Reserved.

#include "AbilitySystem/GPGA_RadialBurst.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Characters/GPCharacterBase.h"
#include "Characters/GPPlayerCharacter.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Framework/GPGameMode.h"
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
		&& !Character->IsDead() && ProjectileCount > 0 && FMath::IsFinite(SpawnRadius) && SpawnRadius >= 0.0f && Weapon;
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
	QueryParams.AddIgnoredActor(Weapon);
	for (int32 Index = 0; Index < ProjectileCount; ++Index)
	{
		const float Angle = 2.0f * PI * static_cast<float>(Index) / static_cast<float>(ProjectileCount);
		const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		const FVector SpawnLocation = Center + Direction * SpawnRadius;
		FHitResult Obstruction;
		if (SpawnRadius > KINDA_SMALL_NUMBER && Character->GetWorld()->LineTraceSingleByChannel(
			Obstruction, Center, SpawnLocation, ECC_Visibility, QueryParams))
		{
			continue;
		}
		if (Weapon->SpawnProjectileAt(SpawnLocation, Direction, Weapon->GetBaseDamage()))
		{
			++SpawnedCount;
		}
	}

	if (SpawnedCount > 0)
	{
		OnBurstFired(Center);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
	}
	else
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 环射没有成功生成弹丸"), *GetNameSafe(Character));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	}
}
