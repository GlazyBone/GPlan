// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/GPEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPWaveDirector.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "TimerManager.h"

namespace
{
	struct FWaveTestWorld
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		AGPGameMode* Mode = nullptr;

		FWaveTestWorld()
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			World->GetWorldSettings()->DefaultGameMode = AGPGameMode::StaticClass();
			const FURL URL;
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			Mode = World->GetAuthGameMode<AGPGameMode>();
		}

		~FWaveTestWorld()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		// 每个真实引擎帧只推进一次隔离世界，不修改引擎全局帧号。
		bool TickFrame()
		{
			if (LastFrame == GFrameCounter) { return false; }
			LastFrame = GFrameCounter;
			World->Tick(LEVELTICK_All, 0.1f);
			return true;
		}

		uint64 LastFrame = GFrameCounter;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWaveFlowTest, "GPlan.Waves.Flow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWaveFlowTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FWaveTestWorld> Scene = MakeShared<FWaveTestWorld>();
	UWorld* World = Scene->World;
	AGPGameMode* Mode = Scene->Mode;
	if (!TestNotNull(TEXT("游戏模式"), Mode)) { return false; }
	AGPWaveDirector* Director = World->SpawnActorDeferred<AGPWaveDirector>(
		AGPWaveDirector::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("导演"), Director)) { return false; }

	for (int32 Index = 0; Index < 3; ++Index)
	{
		ATargetPoint* Point = World->SpawnActor<ATargetPoint>(FVector(10000, 1000 * Index, 200), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("点位"), Point)) { return false; }
		Director->SpawnPoints.Add(Point);
		FGPEnemyWave& Wave = Director->Waves.AddDefaulted_GetRef();
		Wave.EnemyClass = AGPEnemyCharacter::StaticClass();
		Wave.EnemyCount = Index == 0 ? 2 : (Index == 1 ? 3 : 5);
		Wave.MaxAlive = Index == 0 ? 1 : 2;
		Wave.StartDelay = Index == 0 ? 2.f : 3.f;
		Wave.SpawnInterval = 1.f;
	}
	Director->FinishSpawning(FTransform::Identity);
	TestFalse(TEXT("重复导演拒绝"), Mode->RegisterWaveDirector(Director));
	AGPEnemyCharacter* Unrelated = World->SpawnActor<AGPEnemyCharacter>(FVector(-10000, 0, 200), FRotator::ZeroRotator);
	Mode->NotifyEnemyKilled(Unrelated);
	TestEqual(TEXT("无关击杀忽略"), Mode->GetEnemiesKilled(), 0);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Mode, Kills = 0,
		LastSpawn = -1.0, WaveStart = World->GetTimeSeconds(), Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 300)
		{
			AddError(TEXT("三波测试超时，检查刷怪、补位或切波"));
			return true;
		}
		const int32 WaveIndex = Kills < 2 ? 0 : (Kills < 5 ? 1 : 2);
		if (!TestEqual(TEXT("仅清场后进入下一波"), Director->WaveIndex, WaveIndex)) { return true; }
		const FGPEnemyWave& Wave = Director->Waves[WaveIndex];
		const int32 TotalAtWaveEnd = WaveIndex == 0 ? 2 : (WaveIndex == 1 ? 5 : 10);
		const int32 ExpectedAlive = FMath::Min(Wave.MaxAlive, TotalAtWaveEnd - Kills);
		const int32 Alive = Director->AliveEnemies.Num();
		if (!TestTrue(TEXT("遵循本波上限和剩余名额"), Alive <= ExpectedAlive)) { return true; }
		if (Director->LastSpawnTime != LastSpawn)
		{
			TestTrue(TEXT("生成间隔至少一秒"), LastSpawn < 0.0 || Director->LastSpawnTime - LastSpawn >= 0.999);
			LastSpawn = Director->LastSpawnTime;
			TestTrue(TEXT("未提前开波"), LastSpawn - WaveStart >= Wave.StartDelay - 0.001);
		}
		// 每波开始先等到上限再杀，第一只多等一个生成间隔，检查不会超刷。
		if (Alive < ExpectedAlive || (Kills == 0 && Scene->World->GetTimeSeconds() - LastSpawn < 1.2)) { return false; }
		AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(Director->AliveEnemies.CreateConstIterator()->Get());
		if (!TestNotNull(TEXT("存活敌人"), Enemy)) { return true; }
		Enemy->HandleDeath(nullptr, nullptr);
		Mode->NotifyEnemyKilled(Enemy);
		++Kills;
		TestEqual(TEXT("重复通知只计一次"), Mode->GetEnemiesKilled(), Kills);
		if (Kills < 10)
		{
			if (!TestFalse(TEXT("包括第五杀在内均不能提前胜利"), Mode->IsMatchEnded())) { return true; }
			if (Kills == TotalAtWaveEnd) { WaveStart = Scene->World->GetTimeSeconds(); }
			return false;
		}
		bool bWon = false;
		int32 FinalKills = 0;
		Mode->GetMatchResult(bWon, FinalKills);
		TestTrue(TEXT("第三波清场胜利"), Mode->IsMatchEnded() && bWon);
		TestEqual(TEXT("最后一杀计入"), FinalKills, 10);
		TestFalse(TEXT("终局停止导演"), Director->bRunning);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWaveRecoveryTest, "GPlan.Waves.Recovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWaveRecoveryTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FWaveTestWorld> Scene = MakeShared<FWaveTestWorld>();
	UWorld* World = Scene->World;
	ATargetPoint* Point = World->SpawnActor<ATargetPoint>(FVector(12000, 0, 200), FRotator::ZeroRotator);
	AGPWaveDirector* Director = World->SpawnActorDeferred<AGPWaveDirector>(
		AGPWaveDirector::StaticClass(), FTransform::Identity);
	if (!TestTrue(TEXT("创建恢复测试场景"), Point && Director && Scene->Mode)) { return false; }
	FGPEnemyWave& Wave = Director->Waves.AddDefaulted_GetRef();
	Wave.EnemyClass = AGPEnemyCharacter::StaticClass();
	Wave.EnemyCount = 4;
	Wave.MaxAlive = 2;
	Wave.StartDelay = 0.f;
	Director->SpawnPoints.Add(Point);
	Director->FinishSpawning(FTransform::Identity);
	TestEqual(TEXT("零延迟立即生成"), Director->AliveEnemies.Num(), 1);
	Point->Destroy();

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Frame = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		++Frame;
		if (Frame == 14)
		{
			TestEqual(TEXT("点位失效时保留名额"), Director->SpawnedCount, 1);
			TestTrue(TEXT("无可用点位时已安排重试"), Director->ConsecutiveFailures > 0);
			Director->SpawnPoints[0] = Scene->World->SpawnActor<ATargetPoint>(FVector(14000, 0, 200), FRotator::ZeroRotator);
		}
		else if (Frame == 26)
		{
			if (!TestEqual(TEXT("恢复后达到存活上限"), Director->AliveEnemies.Num(), 2)) { return true; }
			AActor* Removed = Director->AliveEnemies.CreateConstIterator()->Get();
			if (!TestNotNull(TEXT("可销毁对象"), Removed)) { return true; }
			Removed->Destroy();
			TestEqual(TEXT("异常销毁归还名额"), Director->SpawnedCount, 1);
			TestEqual(TEXT("异常销毁不计杀"), Scene->Mode->GetEnemiesKilled(), 0);
		}
		else if (Frame == 39)
		{
			if (!TestEqual(TEXT("异常销毁后补位"), Director->AliveEnemies.Num(), 2)) { return true; }
			AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(Director->AliveEnemies.CreateConstIterator()->Get());
			if (!TestNotNull(TEXT("补位前的敌人"), Enemy)) { return true; }
			Enemy->HandleDeath(nullptr, nullptr);
			TestTrue(TEXT("失败前存在补位计时器"), Scene->World->GetTimerManager().IsTimerActive(Director->SpawnTimer));
			APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
			APawn* Pawn = Scene->World->SpawnActor<APawn>();
			if (!TestTrue(TEXT("接管玩家"), Controller && Pawn)) { return true; }
			Controller->Possess(Pawn);
			Scene->Mode->NotifyPlayerDied(Pawn);
			TestTrue(TEXT("玩家死亡结束"), Scene->Mode->IsMatchEnded());
			TestFalse(TEXT("失败停止导演"), Director->bRunning);
			TestFalse(TEXT("补位计时器已清除"), Scene->World->GetTimerManager().IsTimerActive(Director->SpawnTimer));
		}
		else if (Frame == 69)
		{
			TestEqual(TEXT("失败后未继续生成"), Director->SpawnedCount, 2);
			TestEqual(TEXT("终局清理存活名单"), Director->AliveEnemies.Num(), 0);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWaveInvalidTest, "GPlan.Waves.InvalidAndLegacy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWaveInvalidTest::RunTest(const FString& Parameters)
{
	{
		FWaveTestWorld TestWorld;
		AGPWaveDirector* Director = TestWorld.World->SpawnActor<AGPWaveDirector>();
		if (!TestNotNull(TEXT("空配置导演"), Director)) { return false; }
		TestFalse(TEXT("无配置不运行"), Director->bRunning);
		AGPEnemyCharacter* Enemy = TestWorld.World->SpawnActor<AGPEnemyCharacter>();
		for (int32 Index = 0; Index < 5; ++Index) { TestWorld.Mode->NotifyEnemyKilled(Enemy); }
		TestFalse(TEXT("无效配置不回退五杀"), TestWorld.Mode->IsMatchEnded());
	}
	{
		FWaveTestWorld TestWorld;
		AGPEnemyCharacter* Enemy = TestWorld.World->SpawnActor<AGPEnemyCharacter>();
		for (int32 Index = 0; Index < 5; ++Index) { TestWorld.Mode->NotifyEnemyKilled(Enemy); }
		TestTrue(TEXT("旧模式五杀胜利"), TestWorld.Mode->IsMatchEnded());
	}
	return true;
}

#endif
