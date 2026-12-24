// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/GPEnemyCharacter.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Tests/GPStoryTestTypes.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "GameplayAbilitySpec.h"
#include "Combat/GPProjectile.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "Framework/GPPlayerState.h"
#include "GameplayEffect.h"
#include "Characters/GPPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TargetPoint.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/GPCampaignDirector.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPPlayerController.h"
#include "UI/GPCombatHUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

namespace
{
	struct FCampaignTestWorld
	{
		UGameInstance* Instance;
		UWorld* World;
		AGPGameMode* Mode;
		uint64 LastFrame = GFrameCounter;

		FCampaignTestWorld()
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

		~FCampaignTestWorld()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		bool TickFrame()
		{
			if (LastFrame == GFrameCounter) { return false; }
			LastFrame = GFrameCounter;
			World->Tick(LEVELTICK_All, 0.1f);
			return true;
		}

		AGPCampaignDirector* CreateCampaign()
		{
			AGPCampaignDirector* Director = World->SpawnActorDeferred<AGPCampaignDirector>(
				AGPCampaignDirector::StaticClass(), FTransform::Identity);
			if (!Director) { return nullptr; }
			for (int32 Index = 0; Index < 2; ++Index)
			{
				FGPCampaignArea& Area = Director->Areas.AddDefaulted_GetRef();
				Area.AreaId = Index == 0 ? FName(TEXT("A")) : FName(TEXT("B"));
				Area.EntryTrigger = World->SpawnActor<ATriggerBox>(FVector(1000 * (Index + 1), 0, 200), FRotator::ZeroRotator);
				UBoxComponent* Box = Area.EntryTrigger->FindComponentByClass<UBoxComponent>();
				Box->SetBoxExtent(FVector(100));
				Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				Box->SetCollisionResponseToAllChannels(ECR_Ignore);
				Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
				Box->SetGenerateOverlapEvents(true);
				for (int32 PointIndex = 0; PointIndex < 2; ++PointIndex)
				{
					Area.SpawnPoints.Add(World->SpawnActor<ATargetPoint>(
						FVector(10000 + Index * 4000 + PointIndex * 1000, 0, 200), FRotator::ZeroRotator));
				}
				for (int32 WaveIndex = 0; WaveIndex <= Index; ++WaveIndex)
				{
					FGPEnemyWave& Wave = Area.Waves.AddDefaulted_GetRef();
					Wave.EnemyClass = AGPEnemyCharacter::StaticClass();
					Wave.EnemyCount = 2;
					Wave.MaxAlive = Index == 0 ? 1 : 2;
					Wave.StartDelay = WaveIndex == 0 ? 0.f : 0.3f;
					Wave.SpawnInterval = 0.2f;
				}
			}
			return Director;
		}

		AGPCampaignDirector* CreateCheckpointCampaign()
		{
			Mode->DefaultPawnClass = AGPPlayerCharacter::StaticClass();
			AGPCampaignDirector* Director = CreateCampaign();
			if (!Director) { return nullptr; }
			Director->bUseAreaCheckpoints = true;
			Director->RespawnDelay = 0.f;
			for (int32 Index = 0; Index < Director->Areas.Num(); ++Index)
			{
				Director->Areas[Index].RespawnPoint = World->SpawnActor<ATargetPoint>(
					FVector(500 + Index * 1000, 0, 200), FRotator::ZeroRotator);
			}
			return Director;
		}

		AGPPlayerCharacter* CreatePlayer()
		{
			APlayerController* Controller = World->SpawnActor<APlayerController>();
			AGPPlayerCharacter* Player = World->SpawnActor<AGPPlayerCharacter>(FVector(0, 0, 200), FRotator::ZeroRotator);
			if (Controller && Player) { Controller->Possess(Player); }
			return Player;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignFlowTest, "GPlan.Campaign.Flow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignFlowTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	AGPCampaignDirector* Director = Scene->CreateCampaign();
	if (!TestNotNull(TEXT("战役导演"), Director)) { return false; }
	Director->FinishSpawning(FTransform::Identity);
	AGPPlayerCharacter* Player = Scene->CreatePlayer();
	if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
	TestTrue(TEXT("开场等待 A"), Director->State == AGPCampaignDirector::EState::Waiting && !Director->CurrentWave);
	// 使用真实胶囊重叠触发 Actor 委托。
	Player->SetActorLocation(FVector(2000, 0, 200));
	TestFalse(TEXT("越序进入不排队"), Director->CurrentWave != nullptr);
	AGPEnemyCharacter* Unrelated = Scene->World->SpawnActor<AGPEnemyCharacter>(FVector(-10000, 0, 200), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("无关敌人"), Unrelated)) { return false; }
	Unrelated->SetActorLocation(FVector(1000, 0, 200));
	TestFalse(TEXT("AI 进入无效"), Director->CurrentWave != nullptr);
	Unrelated->SetActorLocation(FVector(-10000, 0, 200));
	Player->SetActorLocation(FVector(1000, 0, 200));
	AGPWaveDirector* FirstWave = Director->CurrentWave;
	if (!TestNotNull(TEXT("实际重叠启动 A"), FirstWave)) { return false; }
	Player->SetActorLocation(FVector(0, 0, 200));
	Player->SetActorLocation(FVector(1000, 0, 200));
	TestTrue(TEXT("重复进入不重启"), Director->CurrentWave == FirstWave);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Player, Unrelated,
		Frames = 0, bEnteredB = false, LastAEnemy = TWeakObjectPtr<AGPEnemyCharacter>(), WaveClearTime = -1.0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 200) { AddError(TEXT("战役推进超时")); return true; }
		if (!bEnteredB && Director->State == AGPCampaignDirector::EState::Waiting)
		{
			TestEqual(TEXT("A 最后一杀计入"), Scene->Mode->GetEnemiesKilled(), 2);
			TestFalse(TEXT("区间不结算"), Scene->Mode->IsMatchEnded());
			TestTrue(TEXT("区间没有导演"), Director->CurrentWave == nullptr);
			Scene->Mode->NotifyEnemyKilled(Unrelated);
			TestEqual(TEXT("区间无关击杀忽略"), Scene->Mode->GetEnemiesKilled(), 2);
			Player->SetActorLocation(FVector(0, 0, 200));
			Player->SetActorLocation(FVector(2000, 0, 200));
			TestTrue(TEXT("重新进入 B"), Director->CurrentWave != nullptr);
			bEnteredB = true;
			// 关卡演出可能清理上一区域已使用的入口，不能中断 B 的波次。
			Director->Areas[0].EntryTrigger->Destroy();
			if (!TestNotNull(TEXT("回收 A 的入口不影响 B"), Director->CurrentWave.Get())) { return true; }
			if (LastAEnemy.IsValid()) { LastAEnemy->Destroy(); }
			TestEqual(TEXT("旧尸体销毁不计数"), Scene->Mode->GetEnemiesKilled(), 2);
		}
		for (TActorIterator<AGPEnemyCharacter> It(Scene->World); It; ++It)
		{
			if (*It == Unrelated || It->IsDead()) { continue; }
			AGPEnemyCharacter* Enemy = *It;
			if (WaveClearTime >= 0.0)
			{
				TestTrue(TEXT("B 第二波遵守等待时间"), Scene->World->GetTimeSeconds() - WaveClearTime >= 0.299);
				WaveClearTime = -1.0;
			}
			Enemy->HandleDeath(nullptr, nullptr);
			const int32 Total = Scene->Mode->GetEnemiesKilled();
			Scene->Mode->NotifyEnemyKilled(Enemy);
			TestEqual(TEXT("重复死亡不计数"), Scene->Mode->GetEnemiesKilled(), Total);
			if (Total == 2) { LastAEnemy = Enemy; }
			if (Total == 4) { WaveClearTime = Scene->World->GetTimeSeconds(); }
			if (Total == 2)
			{
				TestTrue(TEXT("清场后等待 B"), Director->State == AGPCampaignDirector::EState::Waiting);
				TestFalse(TEXT("A 清场不胜利"), Scene->Mode->IsMatchEnded());
			}
			if (Total == 5) { TestFalse(TEXT("第五杀仍在战斗"), Scene->Mode->IsMatchEnded()); }
			if (Total == 6)
			{
				bool bWon = false;
				int32 FinalKills = 0;
				Scene->Mode->GetMatchResult(bWon, FinalKills);
				TestTrue(TEXT("末区胜利"), Scene->Mode->IsMatchEnded() && bWon);
				TestEqual(TEXT("末杀计入"), FinalKills, 6);
				TestTrue(TEXT("终局释放导演"), Director->CurrentWave == nullptr);
				return true;
			}
			break;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignFailureTest, "GPlan.Campaign.Failure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignFailureTest::RunTest(const FString& Parameters)
{
	for (bool bEnter : {false, true})
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		AGPCampaignDirector* Director = Scene->CreateCampaign();
		if (!TestNotNull(TEXT("导演"), Director)) { return false; }
		Director->FinishSpawning(FTransform::Identity);
		AGPPlayerCharacter* Player = Scene->CreatePlayer();
		if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
		if (bEnter)
		{
			Player->SetActorLocation(FVector(1000, 0, 200));
			if (!TestNotNull(TEXT("战斗中导演"), Director->CurrentWave.Get())) { return false; }
		}
		Scene->Mode->NotifyPlayerDied(Player);
		TestTrue(TEXT("死亡结束"), Scene->Mode->IsMatchEnded());
		TestTrue(TEXT("停止战役"), Director->State == AGPCampaignDirector::EState::Stopped && !Director->CurrentWave);
		Player->SetActorLocation(FVector(2000, 0, 200));
		Player->SetActorLocation(FVector(1000, 0, 200));
		TestTrue(TEXT("终局入口无效"), Director->CurrentWave == nullptr);
		TestEqual(TEXT("失败不增加击杀"), Scene->Mode->GetEnemiesKilled(), 0);
	}
	for (bool bDestroyWave : {false, true})
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		AGPCampaignDirector* Director = Scene->CreateCampaign();
		if (!TestNotNull(TEXT("导演"), Director)) { return false; }
		Director->FinishSpawning(FTransform::Identity);
		AGPPlayerCharacter* Player = Scene->CreatePlayer();
		if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
		if (bDestroyWave)
		{
			Player->SetActorLocation(FVector(1000, 0, 200));
			if (!TestNotNull(TEXT("运行中导演"), Director->CurrentWave.Get())) { return false; }
			Director->CurrentWave->Destroy();
		}
		else
		{
			Director->Areas[0].EntryTrigger->Destroy();
		}
		TestTrue(TEXT("异常销毁停止战役"), Director->State == AGPCampaignDirector::EState::Stopped && !Director->CurrentWave);
		Player->SetActorLocation(FVector(2000, 0, 200));
		TestFalse(TEXT("异常不推进或结算"), Scene->Mode->IsMatchEnded());
		TestEqual(TEXT("异常不计击杀"), Scene->Mode->GetEnemiesKilled(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignInvalidTest, "GPlan.Campaign.Invalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignInvalidTest::RunTest(const FString& Parameters)
{
	for (int32 Case = 0; Case < 7; ++Case)
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		AGPCampaignDirector* Director = Scene->CreateCampaign();
		if (!TestNotNull(TEXT("导演"), Director)) { return false; }
		if (Case == 0) { Director->Areas.Empty(); }
		if (Case == 1) { Director->Areas[1].AreaId = Director->Areas[0].AreaId; }
		if (Case == 2) { Director->Areas[1].EntryTrigger = Director->Areas[0].EntryTrigger; }
		if (Case == 3) { Director->Areas[0].Waves[0].EnemyCount = 0; }
		if (Case == 5) { Scene->World->SpawnActor<AGPWaveDirector>(); }
		Director->FinishSpawning(FTransform::Identity);
		if (Case == 4)
		{
			AGPCampaignDirector* Duplicate = Scene->World->SpawnActor<AGPCampaignDirector>();
			TestNotNull(TEXT("重复战役"), Duplicate);
		}
		if (Case == 6) { Scene->World->SpawnActor<AGPWaveDirector>(); }
		TestTrue(TEXT("非法配置停止"), Director->State == AGPCampaignDirector::EState::Stopped);
		AGPEnemyCharacter* Enemy = Scene->World->SpawnActor<AGPEnemyCharacter>();
		for (int32 Index = 0; Index < 5; ++Index) { Scene->Mode->NotifyEnemyKilled(Enemy); }
		TestFalse(TEXT("不回退旧五杀"), Scene->Mode->IsMatchEnded());
		TestEqual(TEXT("无效击杀不计数"), Scene->Mode->GetEnemiesKilled(), 0);
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignRetryTest, "GPlan.Campaign.Retry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignRetryTest::RunTest(const FString& Parameters)
{
    const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
    AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
    if (!TestNotNull(TEXT("Director"), Director)) { return false; }
    Director->RespawnDelay = 0.1f;
    Director->Areas[1].Waves[1].StartDelay = 2.f;
    Director->FinishSpawning(FTransform::Identity);
    AGPPlayerCharacter* Player = Scene->CreatePlayer();
    if (!TestNotNull(TEXT("Player"), Player)) { return false; }
    APlayerController* Controller = Cast<APlayerController>(Player->GetController());
    AGPPlayerState* PS = Player->GetPlayerState<AGPPlayerState>();
    if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("PlayerState"), PS)) { return false; }
    UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
    if (!TestNotNull(TEXT("ASC"), ASC)) { return false; }
    const int32 AbilityCount = ASC->GetActivatableAbilities().Num();
    Player->SetActorLocation(FVector(1000, 0, 200));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Controller, PS, ASC, AbilityCount,
        Previous = TWeakObjectPtr<AGPPlayerCharacter>(Player), Phase = 0, Frames = 0]() mutable
    {
        if (!Scene->TickFrame()) { return false; }
        if (++Frames > 250) { AddError(TEXT("Retry timed out")); return true; }
        AGPPlayerCharacter* Current = Cast<AGPPlayerCharacter>(Controller->GetPawn());
        auto Damage = [](AGPPlayerCharacter* Target)
        {
            UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
            UGameplayEffect* Effect = NewObject<UGameplayEffect>(GetTransientPackage());
            Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
            FGameplayModifierInfo& Mod = Effect->Modifiers.AddDefaulted_GetRef();
            Mod.Attribute = UGPAttributeSet::GetDamageAttribute();
            Mod.ModifierOp = EGameplayModOp::Additive;
            Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(1000.f));
            TargetASC->ApplyGameplayEffectToSelf(Effect, 1.f, TargetASC->MakeEffectContext());
        };
        if (Phase == 1 || Phase == 3 || Phase == 5)
        {
            if (Director->State == AGPCampaignDirector::EState::Respawning) { return false; }
            if (!TestNotNull(TEXT("New pawn"), Current)) { return true; }
            TestTrue(TEXT("Different pawn"), Current != Previous.Get());
            TestTrue(TEXT("Same state and ASC"), Current->GetPlayerState<AGPPlayerState>() == PS && Current->GetAbilitySystemComponent() == ASC);
            TestTrue(TEXT("New avatar"), ASC->GetAvatarActor() == Current);
            TestEqual(TEXT("Full HP"), Current->GetHP(), Current->GetMaxHP());
            TestEqual(TEXT("No duplicate abilities"), ASC->GetActivatableAbilities().Num(), AbilityCount);
            TestEqual(TEXT("Kills rolled back"), Scene->Mode->GetEnemiesKilled(), Phase == 5 ? 2 : 0);
            TestFalse(TEXT("No match end"), Scene->Mode->IsMatchEnded());
            Previous = Current;
            if (Phase == 5) { Phase = 7; } else { ++Phase; }
        }
        if (!Current) { AddError(TEXT("Missing pawn")); return true; }
        if (Phase == 0 || Phase == 2)
        {
            if (!Director->CurrentWave || Director->CurrentWave->AliveEnemies.IsEmpty()) { return false; }
            AActor* Enemy = Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get();
            CastChecked<AGPEnemyCharacter>(Enemy)->HandleDeath(nullptr, nullptr);
            Damage(Current);
            TestTrue(TEXT("Death deferred"), Current->IsDead() && Controller->GetPawn() == Current);
            Scene->Mode->NotifyPlayerDied(Current);
            ++Phase;
            return false;
        }
        if (Phase == 4)
        {
            if (Director->CurrentWave)
            {
                if (!Director->CurrentWave->AliveEnemies.IsEmpty())
                {
                    AActor* Enemy = Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get();
                    CastChecked<AGPEnemyCharacter>(Enemy)->HandleDeath(nullptr, nullptr);
                }
                return false;
            }
            TestEqual(TEXT("A completed"), Scene->Mode->GetEnemiesKilled(), 2);
            Current->SetActorLocation(FVector(2000, 0, 200));
            if (!Director->CurrentWave) { AddError(TEXT("B did not start")); return true; }
            Phase = 6;
        }
        if (Phase == 7)
        {
            if (Scene->Mode->IsMatchEnded())
            {
                TestEqual(TEXT("Final kills"), Scene->Mode->GetEnemiesKilled(), 6);
                return true;
            }
            if (Director->CurrentWave && !Director->CurrentWave->AliveEnemies.IsEmpty())
            {
                AActor* Enemy = Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get();
                CastChecked<AGPEnemyCharacter>(Enemy)->HandleDeath(nullptr, nullptr);
            }
            return false;
        }
        if (Phase == 6)
        {
            if (Scene->Mode->GetEnemiesKilled() < 4)
            {
                if (!Director->CurrentWave) { AddError(TEXT("Missing B")); return true; }
                if (!Director->CurrentWave->AliveEnemies.IsEmpty())
                {
                    AActor* Enemy = Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get();
                    CastChecked<AGPEnemyCharacter>(Enemy)->HandleDeath(nullptr, nullptr);
                }
                return false;
            }
            Damage(Current);
            TestTrue(TEXT("B death deferred"), Current->IsDead() && Controller->GetPawn() == Current);
            Phase = 5;
            return false;
        }
        return false;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignWaitingRetryTest, "GPlan.Campaign.RetryWaiting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignWaitingRetryTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	Scene->World->SpawnActor<APlayerStart>(FVector(-500, 0, 200), FRotator::ZeroRotator);
	AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
	if (!TestNotNull(TEXT("战役"), Director)) { return false; }
	Director->Areas[0].Waves[0].EnemyCount = 1;
	Director->FinishSpawning(FTransform::Identity);
	AGPPlayerCharacter* Player = Scene->CreatePlayer();
	if (!TestNotNull(TEXT("初始玩家"), Player)) { return false; }
	AController* Controller = Player->GetController();
	if (!TestNotNull(TEXT("控制器"), Controller)) { return false; }
	Player->HandleDeath(nullptr, nullptr);
	TestTrue(TEXT("零延时也不在死亡回调里重生"), Controller->GetPawn() == Player);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Controller,
		Frames = 0, bWaitingForB = false, Stray = TWeakObjectPtr<AGPProjectile>(), Unrelated = TWeakObjectPtr<AGPProjectile>()]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 20 || Scene->Mode->IsMatchEnded()) { AddError(TEXT("等待期重生失败")); return true; }
		AGPPlayerCharacter* Current = Cast<AGPPlayerCharacter>(Controller->GetPawn());
		if (!Current || Current->IsDead()) { return false; }
		if (!bWaitingForB)
		{
			TestTrue(TEXT("首区前回到 PlayerStart"), FMath::IsNearlyEqual(Current->GetActorLocation().X, -500.0));
			Current->SetActorLocation(FVector(1000, 0, 200));
			TActorIterator<AGPEnemyCharacter> Enemy(Scene->World);
			if (!Enemy) { AddError(TEXT("复活后未能进入 A")); return true; }
			FActorSpawnParameters Params;
			Params.Instigator = *Enemy;
			Stray = Scene->World->SpawnActor<AGPProjectile>(FVector(0, 5000, 500), FRotator::ZeroRotator, Params);
			Unrelated = Scene->World->SpawnActor<AGPProjectile>(FVector(0, 6000, 500), FRotator::ZeroRotator);
			if (!Stray.IsValid() || !Unrelated.IsValid()) { AddError(TEXT("测试弹丸生成失败")); return true; }
			Enemy->HandleDeath(nullptr, nullptr);
			Enemy->Destroy();
			TestEqual(TEXT("A 清场计数"), Scene->Mode->GetEnemiesKilled(), 1);
			bWaitingForB = true;
			Current->HandleDeath(nullptr, nullptr);
			return false;
		}
		TestFalse(TEXT("区间复活清除已回收敌人的在途弹丸"), Stray.IsValid());
		TestTrue(TEXT("无关弹丸保留"), Unrelated.IsValid());
		TestEqual(TEXT("保留已清区域的计数"), Scene->Mode->GetEnemiesKilled(), 1);
		TestTrue(TEXT("回最近检查点"), FMath::IsNearlyEqual(Current->GetActorLocation().X, 500.0));
		TestFalse(TEXT("不重刷 A"), bool(TActorIterator<AGPEnemyCharacter>(Scene->World)));
		Current->SetActorLocation(FVector(2000, 0, 200));
		TestTrue(TEXT("重新进入 B 才刷怪"), bool(TActorIterator<AGPEnemyCharacter>(Scene->World)));
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignRetryInvalidTest, "GPlan.Campaign.RetryInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignRetryInvalidTest::RunTest(const FString& Parameters)
{
	// 入口仍在，但演出在玩家进入前回收了复活点。
	{
		FCampaignTestWorld Scene;
		AGPCampaignDirector* Director = Scene.CreateCheckpointCampaign();
		if (!TestNotNull(TEXT("导演"), Director)) { return false; }
		Director->FinishSpawning(FTransform::Identity);
		AGPPlayerCharacter* Player = Scene.CreatePlayer();
		if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
		Director->Areas[0].RespawnPoint->Destroy();
		Player->SetActorLocation(FVector(1000, 0, 200));
		TestTrue(TEXT("复活点失效时安全结算"), Scene.Mode->IsMatchEnded());
		TestFalse(TEXT("不生成敌人"), bool(TActorIterator<AGPEnemyCharacter>(Scene.World)));
	}

	// 等待首区期间失去入口，或战斗死亡时复活点被其他角色占据。
	for (bool bBlocked : {false, true})
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		Scene->World->SpawnActor<APlayerStart>(FVector(-500, 0, 200), FRotator::ZeroRotator);
		AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
		if (!TestNotNull(TEXT("导演"), Director)) { return false; }
		Director->FinishSpawning(FTransform::Identity);
		AGPPlayerCharacter* Player = Scene->CreatePlayer();
		if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
		if (bBlocked)
		{
			Player->SetActorLocation(FVector(1000, 0, 200));
			AGPPlayerCharacter* Blocker = Scene->World->SpawnActor<AGPPlayerCharacter>(
				Director->Areas[0].RespawnPoint->GetActorLocation(), FRotator::ZeroRotator);
			if (!TestNotNull(TEXT("阻挡角色"), Blocker)) { return false; }
		}
		Player->HandleDeath(nullptr, nullptr);
		if (!bBlocked) { Director->Areas[0].EntryTrigger->Destroy(); }
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, bBlocked, Frames = 0]() mutable
		{
			if (!Scene->TickFrame()) { return false; }
			if (!Scene->Mode->IsMatchEnded() && ++Frames < 5) { return false; }
			bool bWon = false;
			int32 Kills = 0;
			Scene->Mode->GetMatchResult(bWon, Kills);
			TestTrue(bBlocked ? TEXT("复活点被阻挡") : TEXT("重试期间入口被移除"),
				Scene->Mode->IsMatchEnded() && !bWon && Kills == 0);
			return true;
		}));
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignStoryTest, "GPlan.Campaign.Story",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignStoryTest::RunTest(const FString& Parameters)
{
	for (bool bCheckpoints : {false, true})
	{
		for (bool bStory : {false, true})
		{
			const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
			// 先接管再启动导演，覆盖反向初始化顺序。
			AGPPlayerCharacter* Player = Scene->CreatePlayer();
			if (!TestNotNull(TEXT("Player"), Player)) { return false; }
			AGPPlayerState* PS = Player->GetPlayerState<AGPPlayerState>();
			if (!TestNotNull(TEXT("PlayerState"), PS)) { return false; }
			AGPCampaignDirector* Director = Scene->CreateCampaign();
			if (!TestNotNull(TEXT("Director"), Director)) { return false; }
			Director->bUseAreaCheckpoints = bCheckpoints;
			Director->bUseStoryUnlocks = bStory;
			for (FGPCampaignArea& Area : Director->Areas)
			{
				Area.RespawnPoint = Scene->World->SpawnActor<ATargetPoint>(FVector(500, 0, 200), FRotator::ZeroRotator);
			}
			Director->Areas[0].Waves[0].EnemyCount = 1;
			Director->Areas[0].UnlocksOnEntry.bThirdPerson = true;
			Director->Areas[1].UnlocksOnEntry.bRadialBurst = true;
			Director->Areas[1].UnlocksOnEntry.bTopDown = true;
			Director->FinishSpawning(FTransform::Identity);
			UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
			const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(FGameplayAbilitySpec(UGPTestRadialBurst::StaticClass(), 1));
			int32 Notifications = 0;
			const FDelegateHandle Listener = PS->OnCampaignUnlocksChanged.AddLambda(
				[&Notifications](const FGPCampaignUnlocks&) { ++Notifications; });
			TestEqual(TEXT("Restriction enabled"), PS->HasStoryRestrictions(), bStory);
			TestTrue(TEXT("First person"), PS->CanUseCamera(EGPCameraMode::FirstPerson));
			TestEqual(TEXT("Initial third person"), PS->CanUseCamera(EGPCameraMode::ThirdPerson), !bStory);
			TestEqual(TEXT("Initial top down"), PS->CanUseCamera(EGPCameraMode::TopDown), !bStory);
			if (bStory)
			{
				TestFalse(TEXT("Owned radial spec cannot activate"), ASC->TryActivateAbility(Handle));
			}
			Player->SetActorLocation(FVector(1000, 0, 200));
			TestEqual(TEXT("Third person after entry"), PS->CanUseCamera(EGPCameraMode::ThirdPerson), true);
			TestEqual(TEXT("Top down remains locked"), PS->CanUseCamera(EGPCameraMode::TopDown), !bStory);
			TestEqual(TEXT("Radial remains locked"), PS->CanUseRadialBurst(), !bStory);
			if (bStory)
			{
				FGPCampaignUnlocks Repeat;
				Repeat.bThirdPerson = true;
				PS->ApplyCampaignUnlocks(Repeat);
				TestEqual(TEXT("One notification"), Notifications, 1);
			}
			for (TActorIterator<AGPEnemyCharacter> It(Scene->World); It; ++It)
			{
				if (!It->IsDead()) { It->HandleDeath(nullptr, nullptr); break; }
			}
			Player->SetActorLocation(FVector(2000, 0, 200));
			TestTrue(TEXT("B grants radial"), PS->CanUseRadialBurst());
			TestTrue(TEXT("B grants top down"), PS->CanUseCamera(EGPCameraMode::TopDown));
			FGPCampaignUnlocks Both;
			Both.bRadialBurst = true;
			Both.bTopDown = true;
			PS->ApplyCampaignUnlocks(Both);
			TestEqual(TEXT("Only new grants notify"), Notifications, bStory ? 2 : 0);
			if (bStory)
			{
				const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
				TestNotNull(TEXT("Radial spec retained"), Spec);
				if (Spec)
				{
					TestTrue(TEXT("GAS eligibility after unlock"), Spec->Ability->CanActivateAbility(Handle, ASC->AbilityActorInfo.Get()));
				}
			}
			PS->OnCampaignUnlocksChanged.Remove(Listener);
		}
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignStoryRespawnTest, "GPlan.Campaign.StoryRespawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignStoryRespawnTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	Scene->Mode->DefaultPawnClass = AGPPlayerCharacter::StaticClass();
	AGPCampaignDirector* Director = Scene->CreateCampaign();
	if (!TestNotNull(TEXT("Director"), Director)) { return false; }
	Director->bUseAreaCheckpoints = true;
	Director->bUseStoryUnlocks = true;
	Director->RespawnDelay = 0.1f;
	Director->Areas[0].UnlocksOnEntry.bTopDown = true;
	for (FGPCampaignArea& Area : Director->Areas)
	{
		Area.RespawnPoint = Scene->World->SpawnActor<ATargetPoint>(FVector(500, 0, 200), FRotator::ZeroRotator);
	}
	Director->FinishSpawning(FTransform::Identity);
	AGPPlayerCharacter* Player = Scene->CreatePlayer();
	if (!TestNotNull(TEXT("Player"), Player)) { return false; }
	APlayerController* Controller = Cast<APlayerController>(Player->GetController());
	AGPPlayerState* PS = Player->GetPlayerState<AGPPlayerState>();
	if (!TestNotNull(TEXT("Controller"), Controller) || !TestNotNull(TEXT("State"), PS)) { return false; }
	Player->SetActorLocation(FVector(1000, 0, 200));
	TestTrue(TEXT("Entry unlock"), PS->CanUseCamera(EGPCameraMode::TopDown));
	TestTrue(TEXT("Entry switches local camera"), Player->IsTopDownCameraMode());
	TestTrue(TEXT("第一人称直接解锁俯视时相机离开颈部"),
		Player->GetCameraBoom()->GetAttachParent() == Player->GetRootComponent());
	TestTrue(TEXT("Camera saved"), PS->GetSavedCameraMode() == EGPCameraMode::TopDown);
	const TSharedRef<int32> Notifications = MakeShared<int32>(0);
	const FDelegateHandle Listener = PS->OnCampaignUnlocksChanged.AddLambda(
		[Notifications](const FGPCampaignUnlocks&) { ++*Notifications; });
	Player->HandleDeath(nullptr, nullptr);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Controller, PS, Notifications, Listener,
		OldPawn = TWeakObjectPtr<AGPPlayerCharacter>(Player), Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		APawn* NewPawn = Controller->GetPawn();
		if (NewPawn == OldPawn.Get() && ++Frames < 100) { return false; }
		TestNotNull(TEXT("New pawn"), NewPawn);
		TestTrue(TEXT("Same player state"), NewPawn && NewPawn->GetPlayerState<AGPPlayerState>() == PS);
		TestTrue(TEXT("Permission retained"), PS->CanUseCamera(EGPCameraMode::TopDown));
		TestTrue(TEXT("Saved camera retained"), PS->GetSavedCameraMode() == EGPCameraMode::TopDown);
		const AGPPlayerCharacter* NewPlayer = Cast<AGPPlayerCharacter>(NewPawn);
		TestTrue(TEXT("Local camera restored"), NewPlayer && NewPlayer->IsTopDownCameraMode());
		TestTrue(TEXT("俯视复活后相机挂到角色根组件"),
			NewPlayer && NewPlayer->GetCameraBoom()->GetAttachParent() == NewPlayer->GetRootComponent());
		TestTrue(TEXT("俯视复活后控制器仍俯视"), Controller->GetControlRotation().Equals(FRotator(-60.f, 0.f, 0.f), 0.1f));
		TestEqual(TEXT("No repeated unlock"), *Notifications, 0);
		PS->OnCampaignUnlocksChanged.Remove(Listener);
		return true;
	}));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCampaignStoryCameraTest, "GPlan.Campaign.StoryCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCampaignStoryCameraTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	AGPCampaignDirector* Director = Scene->CreateCampaign();
	if (!TestNotNull(TEXT("Director"), Director)) { return false; }
	Director->bUseStoryUnlocks = true;
	Director->Areas[0].UnlocksOnEntry.bThirdPerson = true;
	Director->FinishSpawning(FTransform::Identity);
	AGPPlayerCharacter* Player = Scene->CreatePlayer();
	if (!TestNotNull(TEXT("Player"), Player)) { return false; }
	AGPPlayerState* PS = Player->GetPlayerState<AGPPlayerState>();
	if (!TestNotNull(TEXT("State"), PS)) { return false; }
	Player->ToggleCameraMode();
	TestTrue(TEXT("Locked modes skipped"), PS->GetSavedCameraMode() == EGPCameraMode::FirstPerson);
	Player->SetCameraMode(EGPCameraMode::TopDown);
	TestFalse(TEXT("Direct locked mode rejected"), Player->IsTopDownCameraMode());
	Player->SetActorLocation(FVector(1000, 0, 200));
	TestTrue(TEXT("Third person granted on entry"), PS->GetSavedCameraMode() == EGPCameraMode::ThirdPerson);
	UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
	ASC->AddLooseGameplayTag(GPGameplayTags::State_Dodging);
	FGPCampaignUnlocks Unlock;
	Unlock.bTopDown = true;
	PS->ApplyCampaignUnlocks(Unlock);
	TestFalse(TEXT("Switch deferred"), Player->IsTopDownCameraMode());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Player, PS, ASC, Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames == 8)
		{
			TestFalse(TEXT("Still deferred during dodge"), Player->IsTopDownCameraMode());
			ASC->RemoveLooseGameplayTag(GPGameplayTags::State_Dodging);
		}
		if (Frames == 10)
		{
			TestTrue(TEXT("Switch after dodge and transition"), Player->IsTopDownCameraMode());
			TestTrue(TEXT("Saved top down"), PS->GetSavedCameraMode() == EGPCameraMode::TopDown);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponCheckpointFlowTest, "GPlan.Campaign.WeaponCheckpointFlow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponCheckpointFlowTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
	if (!TestNotNull(TEXT("战役"), Director)) { return false; }
	Scene->Mode->DefaultPawnClass = AGPTestCheckpointPlayer::StaticClass();
	Director->Areas[0].Waves[0].EnemyCount = 1;
	Director->Areas[1].Waves.SetNum(1);
	Director->Areas[1].Waves[0].EnemyCount = 2;
	Director->Areas[1].Waves[0].MaxAlive = 1;
	Director->FinishSpawning(FTransform::Identity);
	APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
	AGPTestCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestCheckpointPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("控制器"), Controller) || !TestNotNull(TEXT("玩家"), Player)) { return false; }
	Controller->Possess(Player);
	AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>();
	if (!TestNotNull(TEXT("玩家状态"), State)) { return false; }
	TestFalse(TEXT("首区前无快照"), State->HasWeaponCheckpoint());
	UGPWeaponComponent* Weapons = Player->GetWeaponComponent();
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	TestTrue(TEXT("装备步枪"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	Player->SetActorLocation(FVector(1000, 0, 200));
	if (!TestTrue(TEXT("入 A 保存"), State->HasWeaponCheckpoint() && Director->CurrentWave != nullptr)) { return false; }
	TestTrue(TEXT("首次关键枪授予"), Weapons->GiveKeyWeapon(AGPTestKeyShotgun::StaticClass()));
	TestFalse(TEXT("重复关键枪不授予"), Weapons->GiveKeyWeapon(AGPTestKeyShotgun::StaticClass()));
	TestTrue(TEXT("装备关键枪"), Weapons->TryEquipWeapon(EGPWeaponType::Shotgun));
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	TestTrue(TEXT("切回步枪"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	Weapons->RequestReload();
	Player->StartWeaponFire();

	auto Damage = [](AGPPlayerCharacter* Target)
	{
		UAbilitySystemComponent* ASC = Target->GetAbilitySystemComponent();
		UGameplayEffect* Effect = NewObject<UGameplayEffect>(GetTransientPackage());
		Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
		FGameplayModifierInfo& Mod = Effect->Modifiers.AddDefaulted_GetRef();
		Mod.Attribute = UGPAttributeSet::GetDamageAttribute();
		Mod.ModifierOp = EGameplayModOp::Additive;
		Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(1000.f));
		ASC->ApplyGameplayEffectToSelf(Effect, 1.f, ASC->MakeEffectContext());
	};
	Damage(Player);
	TestTrue(TEXT("真实死亡延迟换人"), Player->IsDead() && Controller->GetPawn() == Player);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Controller, State, Damage,
		Previous = TWeakObjectPtr<AGPPlayerCharacter>(Player), Phase = 0, Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 200 || Scene->Mode->IsMatchEnded()) { AddError(TEXT("武器检查点重试失败或超时")); return true; }
		AGPTestCheckpointPlayer* Current = Cast<AGPTestCheckpointPlayer>(Controller->GetPawn());
		if (!Current || Current->IsDead() || Director->State == AGPCampaignDirector::EState::Respawning) { return false; }
		auto CheckSlots = [this](AGPTestCheckpointPlayer* Pawn, EGPWeaponType Equipped, int32 Rifle, int32 Shotgun)
		{
			FGPWeaponSnapshot Snapshot;
			UGPWeaponComponent* Component = Pawn->GetWeaponComponent();
			if (!TestTrue(TEXT("导出恢复状态"), Component->ExportWeaponSnapshot(Snapshot))) { return; }
			TestTrue(TEXT("恢复手持枪型"), Snapshot.bHasEquipped && Snapshot.EquippedType == Equipped);
			TestEqual(TEXT("三枪槽位"), Snapshot.Slots.Num(), 3);
			const FGPWeaponSlot* P = Snapshot.Slots.Find(EGPWeaponType::Pistol);
			const FGPWeaponSlot* R = Snapshot.Slots.Find(EGPWeaponType::Rifle);
			const FGPWeaponSlot* S = Snapshot.Slots.Find(EGPWeaponType::Shotgun);
			if (!P || !R || !S) { AddError(TEXT("恢复槽位缺失")); return; }
			TestEqual(TEXT("手枪弹匣"), P->MagazineAmmo, 1);
			TestEqual(TEXT("手枪备弹"), P->ReserveAmmo, 0);
			TestEqual(TEXT("步枪弹匣"), R->MagazineAmmo, Rifle);
			TestEqual(TEXT("步枪备弹"), R->ReserveAmmo, 2);
			TestEqual(TEXT("霰弹枪弹匣"), S->MagazineAmmo, Shotgun);
			TestEqual(TEXT("霰弹枪备弹"), S->ReserveAmmo, 4);
			int32 Count = 0;
			for (TActorIterator<AGPWeaponBase> It(Pawn->GetWorld()); It; ++It)
			{
				if (It->GetOwner() == Pawn) { ++Count; }
			}
			TestEqual(TEXT("仅一个手持 Actor"), Count, 1);
		};
		UGPWeaponComponent* Component = Current->GetWeaponComponent();
		if (Phase == 0 || Phase == 1 || Phase == 2 || Phase == 3)
		{
			TestTrue(TEXT("更换 Pawn 且保留 PlayerState"), Previous.Get() != Current && Current->GetPlayerState<AGPPlayerState>() == State);
			TestEqual(TEXT("恢复只广播一次装备"), Current->Listener->Count, 1);
			TestEqual(TEXT("恢复只广播一次弹量"), Current->Listener->AmmoCount, 1);
			TestTrue(TEXT("无旧换弹"), Component->GetReloadState() == EGPReloadState::Idle);
			TestTrue(TEXT("波次已恢复或继续等待"), Director->State == AGPCampaignDirector::EState::Fighting
				|| Director->State == AGPCampaignDirector::EState::Waiting);
			Previous = Current;
			if (Phase == 0 || Phase == 1)
			{
				CheckSlots(Current, EGPWeaponType::Rifle, 2, 3);
				TestEqual(TEXT("战斗击杀回滚"), Scene->Mode->GetEnemiesKilled(), 0);
				TestTrue(TEXT("关键枪不重复授予"), !Component->GiveKeyWeapon(AGPTestKeyShotgun::StaticClass()));
				if (Phase == 0)
				{
					Current->StartWeaponFire();
					Current->StopWeaponFire();
					Damage(Current);
					++Phase;
					return false;
				}
				// 清场时保存实际弹量与手持枪。
				Current->StartWeaponFire();
				Current->StopWeaponFire();
				Component->TryEquipWeapon(EGPWeaponType::Shotgun);
				Current->StartWeaponFire();
				Current->StopWeaponFire();
				if (!Director->CurrentWave || Director->CurrentWave->AliveEnemies.IsEmpty()) { AddError(TEXT("A 波次缺失")); return true; }
				CastChecked<AGPEnemyCharacter>(Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get())->HandleDeath(nullptr, nullptr);
				TestTrue(TEXT("A 清场后等待 B"), Director->State == AGPCampaignDirector::EState::Waiting);
				Damage(Current);
				++Phase;
				return false;
			}
			if (Phase == 2)
			{
				CheckSlots(Current, EGPWeaponType::Shotgun, 1, 2);
				TestEqual(TEXT("区间保留 A 击杀"), Scene->Mode->GetEnemiesKilled(), 1);
				TestTrue(TEXT("区间不重刷 A"), !Director->CurrentWave && Director->State == AGPCampaignDirector::EState::Waiting);
				Current->StartWeaponFire();
				Current->StopWeaponFire();
				Current->SetActorLocation(FVector(2000, 0, 200));
				if (!Director->CurrentWave || Director->CurrentWave->AliveEnemies.IsEmpty()) { AddError(TEXT("B 未启动")); return true; }
				CastChecked<AGPEnemyCharacter>(Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get())->HandleDeath(nullptr, nullptr);
				Damage(Current);
				++Phase;
				return false;
			}
			CheckSlots(Current, EGPWeaponType::Shotgun, 1, 1);
			TestEqual(TEXT("B 重试回到清场击杀"), Scene->Mode->GetEnemiesKilled(), 1);
			TestTrue(TEXT("B 第一波已重启"), Director->CurrentWave && Director->State == AGPCampaignDirector::EState::Fighting
				&& !Director->CurrentWave->AliveEnemies.IsEmpty());
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponCheckpointEdgesTest, "GPlan.Campaign.WeaponCheckpointEdges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponCheckpointEdgesTest::RunTest(const FString& Parameters)
{
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
		Director->bUseAreaCheckpoints = false;
		Director->FinishSpawning(FTransform::Identity);
		APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
		AGPTestCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestCheckpointPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator);
		Controller->Possess(Player);
		Player->SetActorLocation(FVector(1000, 0, 200));
		AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>();
		TestFalse(TEXT("关闭检查点不保存"), State->HasWeaponCheckpoint());
		Player->HandleDeath(nullptr, nullptr);
		TestTrue(TEXT("关闭检查点仍按旧规则结算"), Scene->Mode->IsMatchEnded());
	}
	{
		const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
		AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
		Director->FinishSpawning(FTransform::Identity);
		APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
		AGPTestCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestCheckpointPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator);
		Controller->Possess(Player);
		AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>();
		UGPWeaponComponent* Weapons = Player->GetWeaponComponent();
		Weapons->ClearWeapons();
		TestTrue(TEXT("空持有可保存"), State->SaveWeaponCheckpoint(Weapons));
		TestTrue(TEXT("空快照有效"), State->HasWeaponCheckpoint());
		Weapons->GiveWeapon(AGPTestAmmoRifle::StaticClass());
		Weapons->TryEquipWeapon(EGPWeaponType::Rifle);
		TestTrue(TEXT("恢复空快照"), State->RestoreWeaponCheckpoint(Weapons));
		TestTrue(TEXT("清空枪与槽"), !Weapons->GetCurrentWeapon() && !Weapons->HasWeapon(EGPWeaponType::Rifle));
		TestTrue(TEXT("首次拾取记录"), Weapons->GiveKeyWeapon(AGPTestKeyShotgun::StaticClass()));
		TestTrue(TEXT("补回关键枪"), State->RestoreWeaponCheckpoint(Weapons));
		TestTrue(TEXT("关键枪入槽但不强制切枪"), Weapons->HasWeapon(EGPWeaponType::Shotgun) && !Weapons->GetCurrentWeapon());
		TestTrue(TEXT("重复恢复不叠加"), State->RestoreWeaponCheckpoint(Weapons));
		State->ResetWeaponCheckpoints();
		TestFalse(TEXT("整局重开清空快照"), State->HasWeaponCheckpoint());
		FGPWeaponSnapshot Invalid;
		Invalid.bHasEquipped = true;
		Invalid.EquippedType = EGPWeaponType::Rifle;
		TestFalse(TEXT("无槽位恢复失败"), Weapons->RestoreWeaponSnapshot(Invalid));
		TestTrue(TEXT("失败保留原持有"), Weapons->HasWeapon(EGPWeaponType::Shotgun));
		FGPWeaponSnapshot Snapshot;
		Weapons->ExportWeaponSnapshot(Snapshot);
		Snapshot.bHasEquipped = true;
		Snapshot.EquippedType = EGPWeaponType::Shotgun;
		Snapshot.Slots.FindChecked(EGPWeaponType::Shotgun).MagazineAmmo = 0;
		const FName Socket = Weapons->AttachSocketName;
		Weapons->AttachSocketName = TEXT("MissingSocket");
		AddExpectedMessagePlain(TEXT("未找到武器挂点"), ELogVerbosity::Warning);
		TestFalse(TEXT("挂接失败保留原状态"), Weapons->RestoreWeaponSnapshot(Snapshot));
		TestTrue(TEXT("失败未装备"), !Weapons->GetCurrentWeapon() && Weapons->HasWeapon(EGPWeaponType::Shotgun));
		Weapons->AttachSocketName = Socket;
		TestTrue(TEXT("恢复空匣"), Weapons->RestoreWeaponSnapshot(Snapshot));
		TestTrue(TEXT("空匣重新请求换弹"), Weapons->GetReloadState() == EGPReloadState::Reloading);
		int32 Magazine = -1, Reserve = -1;
		bool bInfinite = false;
		Weapons->GetCurrentAmmo(Magazine, Reserve, bInfinite);
		TestEqual(TEXT("计时前不转弹"), Magazine, 0);
		TestEqual(TEXT("计时前备弹不变"), Reserve, 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponCheckpointFailureTest, "GPlan.Campaign.WeaponCheckpointFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponCheckpointFailureTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
	Director->FinishSpawning(FTransform::Identity);
	APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
	AGPTestCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestCheckpointPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator);
	Controller->Possess(Player);
	Player->SetActorLocation(FVector(1000, 0, 200));
	TestTrue(TEXT("有效快照与波次"), Player->GetPlayerState<AGPPlayerState>()->HasWeaponCheckpoint() && Director->CurrentWave);
	// 模拟新 Pawn 的弹药配置缺失，恢复必须终止重试。
	Scene->Mode->DefaultPawnClass = AGPPlayerCharacter::StaticClass();
	Player->HandleDeath(nullptr, nullptr);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Director, Controller, Player, Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (!Scene->Mode->IsMatchEnded() && ++Frames < 20) { return false; }
		bool bWon = true;
		int32 Kills = -1;
		Scene->Mode->GetMatchResult(bWon, Kills);
		TestTrue(TEXT("恢复失败走失败结算"), Scene->Mode->IsMatchEnded() && !bWon);
		TestTrue(TEXT("不重启波次"), !Director->CurrentWave && Director->State == AGPCampaignDirector::EState::Stopped);
		TestTrue(TEXT("已换 Pawn"), Controller->GetPawn() && Controller->GetPawn() != Player);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponCheckpointBeforeEntryTest, "GPlan.Campaign.WeaponCheckpointBeforeEntry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponCheckpointBeforeEntryTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	Scene->World->SpawnActor<APlayerStart>(FVector(-500, 0, 200), FRotator::ZeroRotator);
	AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
	Director->FinishSpawning(FTransform::Identity);
	Scene->Mode->DefaultPawnClass = AGPTestCheckpointPlayer::StaticClass();
	APlayerController* Controller = Scene->World->SpawnActor<APlayerController>();
	AGPTestCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestCheckpointPlayer>(FVector(0, 0, 200), FRotator::ZeroRotator);
	Controller->Possess(Player);
	AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>();
	Player->HandleDeath(nullptr, nullptr);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Controller, State, Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 20 || Scene->Mode->IsMatchEnded()) { AddError(TEXT("首区前重试失败")); return true; }
		AGPTestCheckpointPlayer* Current = Cast<AGPTestCheckpointPlayer>(Controller->GetPawn());
		if (!Current || Current->IsDead()) { return false; }
		TestFalse(TEXT("首区前仍无快照"), State->HasWeaponCheckpoint());
		TestTrue(TEXT("保留出生默认枪"), Current->GetWeaponComponent()->HasWeapon(EGPWeaponType::Pistol)
			&& Current->GetWeaponComponent()->HasWeapon(EGPWeaponType::Rifle));
		TestEqual(TEXT("默认装备一次"), Current->Listener->Count, 1);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanCheckpointTest, "GPlan.Campaign.HitscanCheckpoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanCheckpointTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FCampaignTestWorld> Scene = MakeShared<FCampaignTestWorld>();
	AGPCampaignDirector* Director = Scene->CreateCheckpointCampaign();
	if (!TestNotNull(TEXT("检查点战役"), Director)) { return false; }
	Scene->Mode->DefaultPawnClass = AGPTestHitscanCheckpointPlayer::StaticClass();
	Director->Areas[0].Waves[0].EnemyCount = 1;
	Director->FinishSpawning(FTransform::Identity);
	AGPPlayerController* Controller = Scene->World->SpawnActor<AGPPlayerController>();
	AGPTestHitscanCheckpointPlayer* Player = Scene->World->SpawnActor<AGPTestHitscanCheckpointPlayer>(
		FVector(0, 0, 200), FRotator::ZeroRotator);
	ACameraActor* Camera = Scene->World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("测试玩家、控制器与相机"), Player && Controller && Camera)) { return false; }
	Controller->Possess(Player);
	Controller->ClientSetHUD(AGPCombatHUD::StaticClass());
	AGPCombatHUD* HUD = Controller->GetHUD<AGPCombatHUD>();
	if (!TestNotNull(TEXT("测试图使用战斗 HUD"), HUD)) { return false; }
	AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>();
	auto* Rifle = Cast<AGPTestHitscanRifle>(Player->GetWeaponComponent()->GetCurrentWeapon());
	if (!TestTrue(TEXT("测试玩家状态与即时命中步枪"), State && Rifle)) { return false; }
	Rifle->SetBaseDamageForTest(100.0f);

	// 首区前用真实普通开火打空一发，入区基线已有消耗。
	Camera->SetActorLocationAndRotation(FVector(0, 0, 300), FRotator(0, 90, 0));
	Controller->SetViewTarget(Camera);
	Controller->PlayerCameraManager->UpdateCamera(0.0f);
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	TestEqual(TEXT("首区前打空后为非满匣"), Player->Listener->LastMagazine, 2);
	Player->SetActorLocation(FVector(1000, 0, 200));
	if (!TestTrue(TEXT("入区保存并生成活敌"), State->HasWeaponCheckpoint() && Director->CurrentWave
		&& !Director->CurrentWave->AliveEnemies.IsEmpty())) { return false; }
	auto* Enemy = CastChecked<AGPEnemyCharacter>(Director->CurrentWave->AliveEnemies.CreateConstIterator()->Get());
	Enemy->OnDeath.AddUniqueDynamic(Player->Listener, &UGPTestWeaponListener::RecordDeath);
	const FVector View = Player->GetActorLocation() + FVector(0, 60, 70);
	Camera->SetActorLocationAndRotation(View, (Enemy->GetActorLocation() - View).Rotation());
	Controller->PlayerCameraManager->UpdateCamera(0.0f);
	Player->StartWeaponFire();
	Player->StopWeaponFire();
	TestTrue(TEXT("普通即时命中和实际 GAS 伤害触发清区"), Enemy->IsDead() && Director->State == AGPCampaignDirector::EState::Waiting);
	TestEqual(TEXT("只处理一次死亡"), Player->Listener->DeathCount, 1);
	TestTrue(TEXT("死亡来源记录原武器"), Player->Listener->LastDamageCauser == Rifle);
	TestEqual(TEXT("清区只记一次击杀"), Scene->Mode->GetEnemiesKilled(), 1);
	TestEqual(TEXT("清区致命一发消耗后剩一发"), Player->Listener->LastMagazine, 1);
	TestEqual(TEXT("真实开火清区后，死亡前仍有命中标记"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	int32 Projectiles = 0;
	for (TActorIterator<AGPProjectile> It(Scene->World); It; ++It) { ++Projectiles; }
	TestEqual(TEXT("清区全程没有实体枪弹"), Projectiles, 0);

	// 区间内使用同一 Data.Damage GE 触发真实玩家死亡和重生。
	UAbilitySystemComponent* Source = Enemy->GetAbilitySystemComponent();
	UAbilitySystemComponent* Target = Player->GetAbilitySystemComponent();
	FGameplayEffectSpecHandle DeathSpec = Source->MakeOutgoingSpec(UGPTestHitscanDamage::StaticClass(), 1.f, Source->MakeEffectContext());
	if (!TestTrue(TEXT("玩家死亡测试 Spec"), DeathSpec.IsValid())) { return false; }
	DeathSpec.Data->SetSetByCallerMagnitude(GPGameplayTags::Data_Damage, 1000.f);
	Source->ApplyGameplayEffectSpecToTarget(*DeathSpec.Data, Target);
	TestTrue(TEXT("区间玩家真实死亡"), Player->IsDead());
	TestNull(TEXT("战役等待重生时隐藏准星"), Controller->GetCombatHUDCharacter());
	TestTrue(TEXT("战役死亡同步清除短提示"), HUD->HitMarkerEndsAt == 0 && HUD->ImpactFlashes.IsEmpty());

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Controller, Director, State, Camera, HUD,
		Previous = TWeakObjectPtr<AGPPlayerCharacter>(Player), Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames > 100 || Scene->Mode->IsMatchEnded())
		{
			AddError(TEXT("区间即时命中检查点重试失败或超时"));
			return true;
		}
		auto* Current = Cast<AGPTestHitscanCheckpointPlayer>(Controller->GetPawn());
		if (!Current || Current == Previous.Get() || Current->IsDead()) { return false; }
		UGPWeaponComponent* Weapons = Current->GetWeaponComponent();
		TestTrue(TEXT("原 PlayerState 和区间状态保留"), Current->GetPlayerState<AGPPlayerState>() == State
			&& Director->State == AGPCampaignDirector::EState::Waiting && !Director->CurrentWave);
		TestTrue(TEXT("恢复原步枪及即时命中"), Weapons->bUsePlayerHitscan
			&& Cast<AGPTestHitscanRifle>(Weapons->GetCurrentWeapon()) != nullptr);
		TestEqual(TEXT("重试恢复清区后的一发"), Current->Listener->LastMagazine, 1);
		TestEqual(TEXT("未多退一发到备弹"), Current->Listener->LastReserve, 2);
		TestEqual(TEXT("保留清区击杀"), Scene->Mode->GetEnemiesKilled(), 1);
		TestTrue(TEXT("正式重生后原战斗 HUD 恢复准星且无旧 X"), Controller->GetHUD() == HUD
			&& Controller->GetCombatHUDCharacter() == Current && HUD->HitMarkerEndsAt == 0);
		// 用恢复的末发实射近处敌人，确认新 Pawn 能向原控制器的 HUD 提交反馈。
		auto* TargetEnemy = Scene->World->SpawnActor<AGPEnemyCharacter>(
			Current->GetActorLocation() + FVector(600, 0, 0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("重生后用于验证新射击的敌人"), TargetEnemy)) { return true; }
		const FVector RespawnView = Current->GetActorLocation() + FVector(0, 60, 70);
		Camera->SetActorLocationAndRotation(RespawnView, (TargetEnemy->GetActorLocation() - RespawnView).Rotation());
		Controller->SetViewTarget(Camera);
		Controller->PlayerCameraManager->UpdateCamera(0.0f);
		Current->StartWeaponFire();
		Current->StopWeaponFire();
		TestEqual(TEXT("恢复的步枪实际命中重生后的目标"), TargetEnemy->GetHP(), 75.0f);
		TestEqual(TEXT("重生后的新命中显示白色 X"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
		return true;
	}));
	return true;
}

#endif
