// Copyright GPlan Project. All Rights Reserved.

#include "Framework/GPCampaignDirector.h"
#include "Components/SceneComponent.h"
#include "Characters/GPPlayerCharacter.h"
#include "Engine/TargetPoint.h"
#include "Engine/TriggerBox.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPPlayerState.h"
#include "Combat/GPWeaponComponent.h"
#include "GameFramework/PlayerController.h"
#include "GPlan.h"

AGPCampaignDirector::AGPCampaignDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
}

void AGPCampaignDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) { return; }
	AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>();
	if (!Mode || !Mode->RegisterCampaignDirector(this)) { return; }
	GameMode = Mode;
	if (!ValidateConfiguration()) { return; }
	if (Mode->UsesStoryUnlocks())
	{
		if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
		{
			if (AGPPlayerState* PlayerState = Controller->GetPlayerState<AGPPlayerState>())
			{
				PlayerState->EnableStoryRestrictions();
			}
		}
	}
	WaitForArea();
}

bool AGPCampaignDirector::ValidateConfiguration() const
{
	if (Areas.IsEmpty())
	{
		UE_LOG(LogGP, Display, TEXT("Campaign %s: no areas"), *GetNameSafe(this));
		return false;
	}
	TSet<FName> Ids;
	TSet<const ATriggerBox*> Triggers;
	for (int32 Index = 0; Index < Areas.Num(); ++Index)
	{
		const FGPCampaignArea& Area = Areas[Index];
		const TCHAR* Reason = nullptr;
		FString WaveReason;
		if (Area.AreaId.IsNone() || Ids.Contains(Area.AreaId)) { Reason = TEXT("empty or duplicate ID"); }
		else if (!IsValid(Area.EntryTrigger) || Area.EntryTrigger->GetWorld() != GetWorld()
			|| Triggers.Contains(Area.EntryTrigger.Get())) { Reason = TEXT("invalid or duplicate trigger"); }
		else if (bUseAreaCheckpoints && GetNetMode() == NM_Standalone
			&& (!IsValid(Area.RespawnPoint) || Area.RespawnPoint->GetWorld() != GetWorld()))
		{
			Reason = TEXT("invalid respawn point");
		}
		else if (!AGPWaveDirector::ValidateWaves(GetWorld(), Area.Waves, Area.SpawnPoints, &WaveReason))
		{
			Reason = *WaveReason;
		}
		if (Reason)
		{
			UE_LOG(LogGP, Display, TEXT("Campaign %s area %d (%s): %s"),
				*GetNameSafe(this), Index, *Area.AreaId.ToString(), Reason);
			return false;
		}
		Ids.Add(Area.AreaId);
		Triggers.Add(Area.EntryTrigger.Get());
	}
	return true;
}

void AGPCampaignDirector::WaitForArea()
{
	const FGPCampaignArea& Area = Areas[AreaIndex];
	// 即使是首区，等待重生时入口也有可能被移除。
	if ((AreaIndex > 0 || State == EState::Respawning) && (!IsValid(Area.EntryTrigger)
		|| !AGPWaveDirector::ValidateWaves(GetWorld(), Area.Waves, Area.SpawnPoints)))
	{
		UE_LOG(LogGP, Display, TEXT("Campaign %s area %s: configuration lost"),
			*GetNameSafe(this), *Area.AreaId.ToString());
		StopCampaign();
		return;
	}
	State = EState::Waiting;
	Area.EntryTrigger->OnDestroyed.AddUniqueDynamic(this, &AGPCampaignDirector::HandleTriggerDestroyed);
	Area.EntryTrigger->OnActorBeginOverlap.AddUniqueDynamic(this, &AGPCampaignDirector::HandleEntry);
	UE_LOG(LogGP, Display, TEXT("Campaign %s: waiting for %s"), *GetNameSafe(this), *Area.AreaId.ToString());
}

void AGPCampaignDirector::HandleEntry(AActor* OverlappedActor, AActor* OtherActor)
{
	if (State != EState::Waiting || !GameMode.IsValid() || GameMode->IsMatchEnded()) { return; }
	const FGPCampaignArea& Area = Areas[AreaIndex];
	if (OverlappedActor != Area.EntryTrigger) { return; }
	AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(OtherActor);
	APlayerController* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!Controller || Controller->GetPawn() != Player || Player->IsDead()) { return; }

	if (bUseAreaCheckpoints && GetWorld()->GetNetMode() == NM_Standalone)
	{
		// 预检与首次进入可能相隔多场战斗，不能直接解引用已销毁的复活点。
		if (!IsValid(Area.RespawnPoint))
		{
			UE_LOG(LogGP, Display, TEXT("Campaign %s area %s: respawn point lost"),
				*GetNameSafe(this), *Area.AreaId.ToString());
			GameMode->FinishMatch(false);
			return;
		}
		Checkpoint.AreaId = Area.AreaId;
		Checkpoint.RespawnTransform = FTransform(Area.RespawnPoint->GetActorRotation(), Area.RespawnPoint->GetActorLocation());
		Checkpoint.EntryKills = GameMode->GetEnemiesKilled();
		SaveWeaponCheckpoint(Player);
	}
	// 已触发的入口允许被关卡演出回收，不能再影响后续战斗。
	if (GameMode->UsesStoryUnlocks())
	{
		if (AGPPlayerState* PlayerState = Controller->GetPlayerState<AGPPlayerState>())
		{
			PlayerState->EnableStoryRestrictions();
			PlayerState->ApplyCampaignUnlocks(Area.UnlocksOnEntry);
		}
	}
	UnbindEntry(*OverlappedActor);
	StartArea();
}

void AGPCampaignDirector::SaveWeaponCheckpoint(AGPPlayerCharacter* Player)
{
	if (!GameMode.IsValid() || !GameMode->UsesWeaponCheckpoints() || !Player || Player->IsDead()) { return; }
	if (AGPPlayerState* PlayerState = Player->GetPlayerState<AGPPlayerState>())
	{
		PlayerState->SaveWeaponCheckpoint(Player->GetWeaponComponent());
	}
}

bool AGPCampaignDirector::StartArea()
{
	const FGPCampaignArea& Area = Areas[AreaIndex];
	State = EState::Fighting;
	// FinishSpawning 会同步注册并可能立即生成第一名敌人。
	CurrentWave = GetWorld()->SpawnActorDeferred<AGPWaveDirector>(
		AGPWaveDirector::StaticClass(), FTransform::Identity, this);
	if (!CurrentWave)
	{
		UE_LOG(LogGP, Display, TEXT("Campaign %s area %s: wave creation failed"),
			*GetNameSafe(this), *Area.AreaId.ToString());
		StopCampaign();
		return false;
	}
	CurrentWave->Waves = Area.Waves;
	CurrentWave->SpawnPoints = Area.SpawnPoints;
	CurrentWave->FinishSpawning(FTransform::Identity);
	if (!IsValid(CurrentWave) || !CurrentWave->bRunning || State != EState::Fighting)
	{
		UE_LOG(LogGP, Display, TEXT("Campaign %s area %s: wave failed to start"),
			*GetNameSafe(this), *Area.AreaId.ToString());
		StopCampaign();
		return false;
	}
	UE_LOG(LogGP, Display, TEXT("Campaign %s: entered %s"), *GetNameSafe(this), *Area.AreaId.ToString());
	return true;
}

bool AGPCampaignDirector::BeginRetry(int32 TotalKills)
{
	if (State != EState::Waiting && State != EState::Fighting) { return false; }
	bRetryFighting = State == EState::Fighting;
	if (bRetryFighting && (Checkpoint.AreaId != Areas[AreaIndex].AreaId || !CurrentWave)) { return false; }
	if (!bRetryFighting)
	{
		if (IsValid(Areas[AreaIndex].EntryTrigger)) { UnbindEntry(*Areas[AreaIndex].EntryTrigger); }
	}
	State = EState::Respawning;
	if (bRetryFighting)
	{
		CurrentWave->StopWaves();
	}
	else
	{
		Checkpoint.EntryKills = TotalKills;
	}
	return true;
}

bool AGPCampaignDirector::ResumeRetry()
{
	if (State != EState::Respawning) { return false; }
	if (bRetryFighting) { return StartArea(); }
	WaitForArea();
	return State == EState::Waiting;
}

void AGPCampaignDirector::ReleaseWave()
{
	AGPWaveDirector* Wave = CurrentWave;
	CurrentWave = nullptr;
	if (GameMode.IsValid()) { GameMode->ReleaseCampaignWave(Wave); }
	if (IsValid(Wave))
	{
		Wave->StopWaves();
		Wave->Destroy();
	}
}

bool AGPCampaignDirector::CompleteArea()
{
	if (State != EState::Fighting) { return false; }
	if (bUseAreaCheckpoints && GetNetMode() == NM_Standalone)
	{
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		SaveWeaponCheckpoint(Controller ? Cast<AGPPlayerCharacter>(Controller->GetPawn()) : nullptr);
	}
	UE_LOG(LogGP, Display, TEXT("Campaign %s: cleared %s, total kills %d"),
		*GetNameSafe(this), *Areas[AreaIndex].AreaId.ToString(), GameMode->GetEnemiesKilled());
	State = EState::Stopped;
	ReleaseWave();
	++AreaIndex;
	if (AreaIndex == Areas.Num()) { return true; }
	WaitForArea();
	return false;
}

void AGPCampaignDirector::HandleTriggerDestroyed(AActor* DestroyedActor)
{
	UE_LOG(LogGP, Display, TEXT("Campaign %s: trigger destroyed %s"), *GetNameSafe(this), *GetNameSafe(DestroyedActor));
	StopCampaign();
}

void AGPCampaignDirector::UnbindEntry(AActor& Trigger)
{
	Trigger.OnActorBeginOverlap.RemoveDynamic(this, &AGPCampaignDirector::HandleEntry);
	Trigger.OnDestroyed.RemoveDynamic(this, &AGPCampaignDirector::HandleTriggerDestroyed);
}

void AGPCampaignDirector::StopCampaign()
{
	if (State == EState::Waiting)
	{
		ATriggerBox* Trigger = Areas[AreaIndex].EntryTrigger;
		if (IsValid(Trigger)) { UnbindEntry(*Trigger); }
	}
	State = EState::Stopped;
	ReleaseWave();
}

void AGPCampaignDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority()) { StopCampaign(); }
	Super::EndPlay(EndPlayReason);
}
