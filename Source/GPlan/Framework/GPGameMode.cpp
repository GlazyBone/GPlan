//Copyright GPlan Project. All Rights Reserved.

#include "Framework/GPGameMode.h"
#include "GPlan.h"
#include "Framework/GPPlayerState.h"
#include "Framework/GPWaveDirector.h"
#include "Framework/GPCampaignDirector.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Characters/GPPlayerCharacter.h"
#include "Characters/GPEnemyCharacter.h"
#include "Combat/GPProjectile.h"
#include "Combat/GPWeaponComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"


AGPGameMode::AGPGameMode()
{
	PlayerStateClass = AGPPlayerState::StaticClass();
}

bool AGPGameMode::UsesStoryUnlocks() const
{
	return FlowMode == EGPCampaignFlowMode::Campaign && CampaignDirector.IsValid()
		&& CampaignDirector->bUseStoryUnlocks && GetNetMode() == NM_Standalone;
}

bool AGPGameMode::UsesWeaponCheckpoints() const
{
	return FlowMode == EGPCampaignFlowMode::Campaign && CampaignDirector.IsValid()
		&& CampaignDirector->bUseAreaCheckpoints && GetNetMode() == NM_Standalone;
}

bool AGPGameMode::RegisterWaveDirector(AGPWaveDirector* Director)
{
	if (!HasAuthority() || bMatchEnded || !IsValid(Director)
		|| (FlowMode != EGPCampaignFlowMode::Legacy
			&& !(FlowMode == EGPCampaignFlowMode::Campaign && CampaignDirector.IsValid()
				&& CampaignDirector->CurrentWave == Director && !WaveDirector.IsValid())))
	{
		UE_LOG(LogGP, Display, TEXT("Wave director registration rejected: %s"), *GetNameSafe(Director));
		if (FlowMode == EGPCampaignFlowMode::Campaign && CampaignDirector.IsValid()
			&& Director && Director != CampaignDirector->CurrentWave.Get())
		{
			CampaignDirector->StopCampaign();
		}
		return false;
	}
	if (FlowMode == EGPCampaignFlowMode::Legacy) { FlowMode = EGPCampaignFlowMode::Waves; }
	WaveDirector = Director;
	return true;
}

bool AGPGameMode::RegisterCampaignDirector(AGPCampaignDirector* Director)
{
	if (!HasAuthority() || bMatchEnded || !IsValid(Director)) { return false; }
	if (FlowMode != EGPCampaignFlowMode::Legacy)
	{
		UE_LOG(LogGP, Display, TEXT("Campaign director conflict: %s"), *GetNameSafe(Director));
		if (CampaignDirector.IsValid()) { CampaignDirector->StopCampaign(); }
		if (WaveDirector.IsValid()) { WaveDirector->StopWaves(); }
		FlowMode = EGPCampaignFlowMode::Campaign;
		return false;
	}
	FlowMode = EGPCampaignFlowMode::Campaign;
	CampaignDirector = Director;
	return true;
}

void AGPGameMode::ReleaseCampaignWave(AGPWaveDirector* Director)
{
	if (WaveDirector.Get() == Director) { WaveDirector.Reset(); }
}

void AGPGameMode::NotifyWaveDirectorEnded(AGPWaveDirector* Director)
{
	if (WaveDirector.Get() != Director) { return; }
	WaveDirector.Reset();
	if (FlowMode == EGPCampaignFlowMode::Campaign && CampaignDirector.IsValid())
	{
		UE_LOG(LogGP, Display, TEXT("Campaign wave ended unexpectedly: %s"), *GetNameSafe(Director));
		CampaignDirector->StopCampaign();
	}
}

void AGPGameMode::NotifyEnemyKilled(AActor* EnemyActor)
{
	if (!HasAuthority() || bMatchEnded || bRetryPending || !IsValid(EnemyActor)) { return; }
	bool bAllWavesCleared = false;
	if (FlowMode != EGPCampaignFlowMode::Legacy
		&& (!WaveDirector.IsValid() || !WaveDirector->ConsumeEnemyDeath(EnemyActor, bAllWavesCleared)))
	{
		return;
	}
    ++EnemiesKilled;

    UE_LOG(LogGP, Display, TEXT("Enemy killed: %s | Total Kills: %d"), *GetNameSafe(EnemyActor), EnemiesKilled);

    if (FlowMode == EGPCampaignFlowMode::Campaign && bAllWavesCleared)
	{
		if (CampaignDirector.IsValid() && CampaignDirector->CompleteArea()) { FinishMatch(true); }
		return;
	}
    if ((FlowMode == EGPCampaignFlowMode::Waves && bAllWavesCleared)
		|| (FlowMode == EGPCampaignFlowMode::Legacy && KillsToWin > 0 && EnemiesKilled >= KillsToWin))
    {
		FinishMatch(true);
    }
}

void AGPGameMode::NotifyPlayerDied(APawn* PlayerPawn)
{
	if (!HasAuthority() || bMatchEnded || !IsValid(PlayerPawn)) { return; }
	APlayerController* PlayerController = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PlayerController || PlayerController->GetPawn() != PlayerPawn || bRetryPending) { return; }
	AGPCampaignDirector* Campaign = CampaignDirector.Get();
	if (FlowMode == EGPCampaignFlowMode::Campaign && Campaign && Campaign->bUseAreaCheckpoints
		&& GetWorld()->GetNetMode() == NM_Standalone && Campaign->BeginRetry(EnemiesKilled))
	{
		bRetryPending = true;
		RetryController = PlayerController;
		RetryPawn = PlayerPawn;
		RetryDirector = Campaign;
		const float Delay = FMath::Max(0.f, Campaign->RespawnDelay);
		if (Delay > 0.f)
		{
			GetWorldTimerManager().SetTimer(RetryTimer, this, &AGPGameMode::CompletePlayerRetry, Delay, false);
		}
		else
		{
			RetryTimer = GetWorldTimerManager().SetTimerForNextTick(this, &AGPGameMode::CompletePlayerRetry);
		}
		return;
	}
	FinishMatch(false);
}

AGPCampaignDirector* AGPGameMode::GetEnemyProjectileCampaign(const APawn* Source) const
{
	const AGPWaveDirector* Wave = WaveDirector.Get();
	return Wave && Source && Wave->SpawnedEnemies.Contains(Source) ? CampaignDirector.Get() : nullptr;
}

void AGPGameMode::CompletePlayerRetry()
{
	AGPCampaignDirector* Campaign = RetryDirector.Get();
	APlayerController* Controller = RetryController.Get();
	APawn* OldPawn = RetryPawn.Get();
	if (!bRetryPending || bMatchEnded) { return; }
	// 不接管其他逻辑已经替换的 Pawn。
	if (!Campaign || Campaign != CampaignDirector.Get() || !Controller || !OldPawn
		|| Controller->GetPawn() != OldPawn || Campaign->State != AGPCampaignDirector::EState::Respawning)
	{
		UE_LOG(LogGP, Display, TEXT("Campaign retry cancelled: ownership or campaign lost"));
		FinishMatch(false);
		return;
	}

	for (TActorIterator<AGPProjectile> It(GetWorld()); It; ++It)
	{
		if (It->BelongsToCampaign(*Campaign) || It->GetInstigator() == OldPawn) { It->Destroy(); }
	}
	if (AGPWaveDirector* Wave = Campaign->CurrentWave)
	{
		// BeginRetry 已经停刷并解绑补位。移动名单，避免销毁回调改变正在遍历的容器。
		const auto DiscardedEnemies = MoveTemp(Wave->SpawnedEnemies);
		for (const TWeakObjectPtr<AActor>& Enemy : DiscardedEnemies)
		{
			if (Enemy.IsValid()) { Enemy->Destroy(); }
		}
	}
	Campaign->ReleaseWave();

	FTransform Respawn = Campaign->Checkpoint.RespawnTransform;
	if (Campaign->Checkpoint.AreaId.IsNone())
	{
		AActor* Start = FindPlayerStart(Controller);
		if (!Start)
		{
			UE_LOG(LogGP, Display, TEXT("Campaign retry failed: no PlayerStart"));
			FinishMatch(false);
			return;
		}
		Respawn = FTransform(Start->GetActorRotation(), Start->GetActorLocation());
	}
	const UClass* PawnClass = GetDefaultPawnClassForController(Controller);
	const APawn* PawnCDO = PawnClass ? Cast<APawn>(PawnClass->GetDefaultObject()) : nullptr;
	const ACharacter* CharacterCDO = Cast<ACharacter>(PawnCDO);
	const UCapsuleComponent* Capsule = CharacterCDO ? CharacterCDO->GetCapsuleComponent() : nullptr;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(GPCampaignRespawn), false, OldPawn);
	if (!PawnCDO || (Capsule && GetWorld()->OverlapBlockingTestByProfile(Respawn.GetLocation(),
		FQuat::Identity, Capsule->GetCollisionProfileName(),
		FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()), Query)))
	{
		UE_LOG(LogGP, Display, TEXT("Campaign retry failed: blocked respawn or missing pawn class at %s"), *Respawn.GetLocation().ToString());
		FinishMatch(false);
		return;
	}
	Controller->UnPossess();
	OldPawn->Destroy();
	if (Campaign->bRetryFighting) { EnemiesKilled = Campaign->Checkpoint.EntryKills; }
	AGPPlayerState* PlayerState = Controller->GetPlayerState<AGPPlayerState>();
	const bool bRestoreWeapons = UsesWeaponCheckpoints() && PlayerState && PlayerState->HasWeaponCheckpoint();
	{
		// SpawnDefaultPawn 的 BeginPlay 早于 Possess，恢复时跳过出生授枪。
		TGuardValue<bool> RestoreGuard(bSpawningWeaponRestorePawn, bRestoreWeapons);
		RestartPlayerAtTransform(Controller, Respawn);
	}
	// UE 在 Possess 后还会写回复活点朝向，镜头必须在 RestartPlayerAtTransform 返回后恢复。
	if (AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(Controller->GetPawn()))
	{
		if (bRestoreWeapons && (!IsValid(PlayerState) || !PlayerState->RestoreWeaponCheckpoint(Player->GetWeaponComponent())))
		{
			UE_LOG(LogGP, Display, TEXT("Campaign retry failed: weapon checkpoint restoration for %s"), *GetNameSafe(Player));
			FinishMatch(false);
			return;
		}
		Player->RestoreCheckpointCamera();
	}
	else if (bRestoreWeapons)
	{
		UE_LOG(LogGP, Display, TEXT("Campaign retry failed: restored pawn is not a player character"));
		FinishMatch(false);
		return;
	}
	if (!Controller->GetPawn() || !Campaign->ResumeRetry())
	{
		UE_LOG(LogGP, Display, TEXT("Campaign retry failed: pawn or encounter restart"));
		FinishMatch(false);
		return;
	}
	CancelPlayerRetry();
}

void AGPGameMode::CancelPlayerRetry()
{
	GetWorldTimerManager().ClearTimer(RetryTimer);
	bRetryPending = false;
	RetryController.Reset();
	RetryPawn.Reset();
	RetryDirector.Reset();
}

void AGPGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelPlayerRetry();
	Super::EndPlay(EndPlayReason);
}

void AGPGameMode::FinishMatch(bool bWon)
{
	if (!HasAuthority() || bMatchEnded) { return; }
	CancelPlayerRetry();
	bMatchEnded = true;
	bGameWon = bWon;
	if (CampaignDirector.IsValid()) { CampaignDirector->StopCampaign(); }
	if (WaveDirector.IsValid()) { WaveDirector->StopWaves(); }
	UE_LOG(LogGP, Display, TEXT("Match ended: %s | Final Kills: %d"), bWon ? TEXT("Victory") : TEXT("Defeat"), EnemiesKilled);
	if (bWon)
	{
		UE_LOG(LogGP, Display, TEXT("Level Cleared!"));
		OnGameWon.Broadcast();
	}
	OnMatchEnded.Broadcast(bGameWon, EnemiesKilled);
}

void AGPGameMode::GetMatchResult(bool& bOutWon, int32& OutFinalKills) const
{
	bOutWon = bGameWon;
	OutFinalKills = EnemiesKilled;
}
