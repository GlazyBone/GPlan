// Copyright GPlan Project. All Rights Reserved.

#include "Framework/GPWaveDirector.h"
#include "Characters/GPEnemyCharacter.h"
#include "Components/SceneComponent.h"
#include "Engine/TargetPoint.h"
#include "Framework/GPCampaignDirector.h"
#include "Framework/GPGameMode.h"
#include "GPlan.h"
#include "TimerManager.h"

AGPWaveDirector::AGPWaveDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
}

void AGPWaveDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) { return; }
	AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>();
	if (!Mode || !Mode->RegisterWaveDirector(this)) { return; }
	GameMode = Mode;
	if (!ValidateConfiguration())
	{
		UE_LOG(LogGP, Display, TEXT("Wave director %s: invalid configuration, waves stopped"), *GetNameSafe(this));
		return;
	}
	bRunning = true;
	StartWave();
}

bool AGPWaveDirector::ValidateConfiguration() const
{
	return ValidateWaves(GetWorld(), Waves, SpawnPoints);
}

bool AGPWaveDirector::ValidateWaves(const UWorld* World, const TArray<FGPEnemyWave>& InWaves,
	const TArray<TObjectPtr<ATargetPoint>>& InPoints, FString* OutReason)
{
	auto Fail = [OutReason](const FString& Reason)
	{
		if (OutReason) { *OutReason = Reason; }
		return false;
	};
	if (!World) { return Fail(TEXT("missing world")); }
	if (InWaves.IsEmpty()) { return Fail(TEXT("no waves")); }
	if (InPoints.IsEmpty()) { return Fail(TEXT("no spawn points")); }
	for (int32 Index = 0; Index < InPoints.Num(); ++Index)
	{
		const ATargetPoint* Point = InPoints[Index];
		if (!IsValid(Point) || Point->GetWorld() != World)
		{
			return Fail(FString::Printf(TEXT("invalid spawn point %d"), Index));
		}
	}
	for (int32 Index = 0; Index < InWaves.Num(); ++Index)
	{
		const FGPEnemyWave& Wave = InWaves[Index];
		const TCHAR* Reason = nullptr;
		if (!Wave.EnemyClass || Wave.EnemyClass->HasAnyClassFlags(CLASS_Abstract)) { Reason = TEXT("invalid enemy class"); }
		else if (Wave.EnemyCount <= 0 || Wave.MaxAlive <= 0) { Reason = TEXT("invalid enemy count or max alive"); }
		else if (!FMath::IsFinite(Wave.StartDelay) || Wave.StartDelay < 0.f) { Reason = TEXT("invalid start delay"); }
		else if (!FMath::IsFinite(Wave.SpawnInterval) || Wave.SpawnInterval <= 0.f) { Reason = TEXT("invalid spawn interval"); }
		if (Reason)
		{
			return Fail(FString::Printf(TEXT("wave %d: %s"), Index, Reason));
		}
	}
	return true;
}

void AGPWaveDirector::StartWave()
{
	SpawnedCount = 0;
	const float Delay = Waves[WaveIndex].StartDelay;
	UE_LOG(LogGP, Display, TEXT("Wave %d/%d: %d enemies, max alive %d, start delay %.2f s"),
		WaveIndex + 1, Waves.Num(), Waves[WaveIndex].EnemyCount, Waves[WaveIndex].MaxAlive, Delay);
	if (Delay > 0.f)
	{
		GetWorldTimerManager().SetTimer(SpawnTimer, this, &AGPWaveDirector::TrySpawnEnemy, Delay, false);
	}
	else
	{
		TrySpawnEnemy();
	}
}

bool AGPWaveDirector::HasSpawnSlot(const FGPEnemyWave& Wave) const
{
	return SpawnedCount < Wave.EnemyCount && AliveEnemies.Num() < Wave.MaxAlive;
}

void AGPWaveDirector::TrySpawnEnemy()
{
	if (!bRunning || !GameMode.IsValid() || GameMode->IsMatchEnded()) { return; }
	const FGPEnemyWave& Wave = Waves[WaveIndex];
	if (!HasSpawnSlot(Wave)) { return; }
	const double Remaining = LastSpawnTime < 0.0 ? 0.0
		: Wave.SpawnInterval - (GetWorld()->GetTimeSeconds() - LastSpawnTime);
	if (Remaining > 0.0001)
	{
		GetWorldTimerManager().SetTimer(SpawnTimer, this, &AGPWaveDirector::TrySpawnEnemy,
			FMath::Max(static_cast<float>(Remaining), 0.001f), false);
		return;
	}

	for (int32 Attempt = 0; Attempt < SpawnPoints.Num(); ++Attempt)
	{
		ATargetPoint* Point = SpawnPoints[NextPointIndex];
		NextPointIndex = (NextPointIndex + 1) % SpawnPoints.Num();
		if (!IsValid(Point)) { continue; }
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		AGPEnemyCharacter* Enemy = GetWorld()->SpawnActor<AGPEnemyCharacter>(Wave.EnemyClass, Point->GetActorTransform(), Params);
		if (!IsValid(Enemy) || Enemy->IsDead()) { continue; }
		// 生成期间 BeginPlay 可能触发终局。
		if (!bRunning || !GameMode.IsValid() || GameMode->IsMatchEnded()) { return; }
		AliveEnemies.Add(Enemy);
		if (const auto* Campaign = Cast<AGPCampaignDirector>(GetOwner()); Campaign && Campaign->bUseAreaCheckpoints)
		{
			SpawnedEnemies.Add(Enemy);
		}
		Enemy->OnDestroyed.AddUniqueDynamic(this, &AGPWaveDirector::HandleEnemyDestroyed);
		++SpawnedCount;
		LastSpawnTime = GetWorld()->GetTimeSeconds();
		ConsecutiveFailures = 0;
		if (HasSpawnSlot(Wave))
		{
			GetWorldTimerManager().SetTimer(SpawnTimer, this, &AGPWaveDirector::TrySpawnEnemy, Wave.SpawnInterval, false);
		}
		return;
	}
	++ConsecutiveFailures;
	if (ConsecutiveFailures == 1 || ConsecutiveFailures % 10 == 0)
	{
		UE_LOG(LogGP, Display, TEXT("Wave director %s: wave %d spawn blocked or invalid, attempt %d"),
			*GetNameSafe(this), WaveIndex + 1, ConsecutiveFailures);
	}
	GetWorldTimerManager().SetTimer(SpawnTimer, this, &AGPWaveDirector::TrySpawnEnemy,
		FMath::Max(Wave.SpawnInterval, 0.05f), false);
}

bool AGPWaveDirector::ConsumeEnemyDeath(AActor* Enemy, bool& bOutAllWavesCleared)
{
	bOutAllWavesCleared = false;
	if (!bRunning || !AliveEnemies.Remove(Enemy)) { return false; }
	Enemy->OnDestroyed.RemoveDynamic(this, &AGPWaveDirector::HandleEnemyDestroyed);
	const bool bClear = SpawnedCount == Waves[WaveIndex].EnemyCount && AliveEnemies.IsEmpty();
	if (bClear && WaveIndex == Waves.Num() - 1)
	{
		bOutAllWavesCleared = true;
		// 由 GameMode 先记入最后一次击杀，再统一结束对局并停刷。
	}
	else if (bClear)
	{
		++WaveIndex;
		StartWave();
	}
	else
	{
		TrySpawnEnemy();
	}
	return true;
}

void AGPWaveDirector::HandleEnemyDestroyed(AActor* DestroyedActor)
{
	if (!bRunning || !AliveEnemies.Remove(DestroyedActor)) { return; }
	// 未上报死亡的销毁归还名额，保持生成间隔。
	--SpawnedCount;
	TrySpawnEnemy();
}

void AGPWaveDirector::StopWaves()
{
	bRunning = false;
	GetWorldTimerManager().ClearTimer(SpawnTimer);
	for (const TWeakObjectPtr<AActor>& Enemy : AliveEnemies)
	{
		if (Enemy.IsValid()) { Enemy->OnDestroyed.RemoveDynamic(this, &AGPWaveDirector::HandleEnemyDestroyed); }
	}
	AliveEnemies.Empty();
}

void AGPWaveDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		StopWaves();
		if (GameMode.IsValid()) { GameMode->NotifyWaveDirectorEnded(this); }
	}
	Super::EndPlay(EndPlayReason);
}
