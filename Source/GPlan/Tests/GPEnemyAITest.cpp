// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/GPEnemyAIController.h"
#include "Characters/GPEnemyCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyChaseTest, "GPlan.AI.ChaseDistance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPEnemyChaseTest::RunTest(const FString& Parameters)
{
	auto Chase = [](float Distance, bool bHasDecision, bool bWasChasing)
	{
		return AGPEnemyAIController::ShouldChaseAtDistance(Distance, 600.f, 100.f, bHasDecision, bWasChasing);
	};
	TestTrue(TEXT("首次发现超过停止距离立即追击"), Chase(601.f, false, false));
	TestFalse(TEXT("首次发现位于停止距离内保持站定"), Chase(600.f, false, false));
	TestFalse(TEXT("追到停止距离时停止"), Chase(600.f, true, true));
	TestTrue(TEXT("追击中位于滞回区继续追击"), Chase(650.f, true, true));
	TestFalse(TEXT("站定后位于滞回区保持站定"), Chase(650.f, true, false));
	TestFalse(TEXT("恰到恢复临界点保持站定"), Chase(700.f, true, false));
	TestTrue(TEXT("超过恢复临界点恢复追击"), Chase(701.f, true, false));
	TestTrue(TEXT("重新获取目标不继承站定状态"), Chase(650.f, false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyDeathTest, "GPlan.AI.EnemyDeath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPEnemyDeathTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	World->GetWorldSettings()->DefaultGameMode = AGPGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	AGPGameMode* Mode = World->GetAuthGameMode<AGPGameMode>();
	AGPEnemyCharacter* Enemy = World->SpawnActor<AGPEnemyCharacter>();
	if (TestNotNull(TEXT("游戏模式"), Mode) && TestNotNull(TEXT("正式敌人"), Enemy))
	{
		UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
		if (TestNotNull(TEXT("自有 ASC"), ASC))
		{
			TestTrue(TEXT("角色初始化 ActorInfo"), ASC->GetOwnerActor() == Enemy && ASC->GetAvatarActor() == Enemy);
			TestEqual(TEXT("初始血量"), Enemy->GetHP(), 100.f);
			Enemy->HandleDeath(nullptr, nullptr);
			Enemy->HandleDeath(nullptr, nullptr);
			TestTrue(TEXT("死亡状态"), Enemy->IsDead());
			TestFalse(TEXT("死亡关闭碰撞"), Enemy->GetActorEnableCollision());
			TestEqual(TEXT("死亡标签仅添加一次"), ASC->GetTagCount(GPGameplayTags::State_Dead), 1);
			TestEqual(TEXT("重复死亡仅上报一次"), Mode->GetFinalKills(), 1);
		}
	}

	World->BeginTearingDown();
	World->EndPlay(EEndPlayReason::Quit);
	Instance->Shutdown();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
