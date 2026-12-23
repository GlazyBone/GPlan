// Copyright GPlan Project. All Rights Reserved.


#include "Framework/GPPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "Framework/GPGameMode.h"
#include "Combat/GPWeaponComponent.h"

bool AGPPlayerState::SaveWeaponCheckpoint(const UGPWeaponComponent* Weapons)
{
	if (!HasAuthority() || !Weapons) { return false; }
	FGPWeaponSnapshot Snapshot;
	if (!Weapons->ExportWeaponSnapshot(Snapshot)) { return false; }
	WeaponCheckpoint = MoveTemp(Snapshot);
	bHasWeaponCheckpoint = true;
	return true;
}

bool AGPPlayerState::RestoreWeaponCheckpoint(UGPWeaponComponent* Weapons) const
{
	if (!HasAuthority() || !Weapons || !bHasWeaponCheckpoint) { return false; }
	FGPWeaponSnapshot Snapshot = WeaponCheckpoint;
	// 首次拾取只补缺失槽位，区域基线中的实际弹量优先。
	for (const auto& Entry : FirstKeyWeapons)
	{
		if (!Snapshot.Slots.Contains(Entry.Key)) { Snapshot.Slots.Add(Entry.Key, Entry.Value); }
	}
	return Weapons->RestoreWeaponSnapshot(Snapshot);
}

void AGPPlayerState::RecordFirstKeyWeapon(EGPWeaponType Type, const FGPWeaponSlot& Slot)
{
	const AGPGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AGPGameMode>() : nullptr;
	if (!HasAuthority() || !Mode || !Mode->UsesWeaponCheckpoints()
		|| (Type != EGPWeaponType::Rifle && Type != EGPWeaponType::Shotgun)) { return; }
	FirstKeyWeapons.FindOrAdd(Type, Slot);
}

void AGPPlayerState::ResetWeaponCheckpoints()
{
	if (!HasAuthority()) { return; }
	WeaponCheckpoint = FGPWeaponSnapshot();
	FirstKeyWeapons.Reset();
	bHasWeaponCheckpoint = false;
}

AGPPlayerState::AGPPlayerState()
{
	//创建技能系统组件，并开启网络复制
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	//玩家采用Mixed：自己接收完整GE/冷却，其他客户端只收最小同步
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	//创建属性集
	AttributeSet = CreateDefaultSubobject<UGPAttributeSet>(TEXT("AttributeSet"));

	//设置PlayerState的网络更新频率为100Hz，保证客户端预测的流畅性
	SetNetUpdateFrequency(100.0f);
}

UAbilitySystemComponent* AGPPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AGPPlayerState::PrepareForPawn(APawn* InPawn)
{
	if (!InPawn || !AbilitySystemComponent || !AttributeSet) { return; }
	if (HasAuthority())
	{
		if (const AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>(); Mode && Mode->UsesStoryUnlocks())
		{
			EnableStoryRestrictions();
		}
	}
	const bool bNewPawn = !bHasAvatarPawn || LastAvatarPawn.Get() != InPawn;
	if (HasAuthority() && bNewPawn && bLifeEndedByDeath)
	{
		AbilitySystemComponent->CancelAllAbilities();
		AbilitySystemComponent->RemoveActiveEffects(FGameplayEffectQuery());
		AbilitySystemComponent->RemoveLooseGameplayTag(GPGameplayTags::State_Dead);
		AttributeSet->SetHP(AttributeSet->GetMaxHP());
		bLifeEndedByDeath = false;
	}
	LastAvatarPawn = InPawn;
	bHasAvatarPawn = true;
}

void AGPPlayerState::EnableStoryRestrictions()
{
	if (!HasAuthority() || bStoryRestricted) { return; }
	bStoryRestricted = true;
	OnCampaignUnlocksChanged.Broadcast(FGPCampaignUnlocks());
}

void AGPPlayerState::ApplyCampaignUnlocks(const FGPCampaignUnlocks& Unlocks)
{
	if (!HasAuthority() || !bStoryRestricted) { return; }
	FGPCampaignUnlocks Added;
	Added.bThirdPerson = Unlocks.bThirdPerson && !StoryUnlocks.bThirdPerson;
	Added.bRadialBurst = Unlocks.bRadialBurst && !StoryUnlocks.bRadialBurst;
	Added.bTopDown = Unlocks.bTopDown && !StoryUnlocks.bTopDown;
	if (!Added.bThirdPerson && !Added.bRadialBurst && !Added.bTopDown) { return; }
	StoryUnlocks.bThirdPerson |= Added.bThirdPerson;
	StoryUnlocks.bRadialBurst |= Added.bRadialBurst;
	StoryUnlocks.bTopDown |= Added.bTopDown;
	OnCampaignUnlocksChanged.Broadcast(Added);
}

bool AGPPlayerState::CanUseCamera(EGPCameraMode Mode) const
{
	if (!bStoryRestricted) { return true; }
	switch (Mode)
	{
	case EGPCameraMode::FirstPerson: return true;
	case EGPCameraMode::ThirdPerson: return StoryUnlocks.bThirdPerson;
	case EGPCameraMode::TopDown: return StoryUnlocks.bTopDown;
	default: return false;
	}
}

void AGPPlayerState::NotifyPawnDeath()
{
	bLifeEndedByDeath = true;
}
