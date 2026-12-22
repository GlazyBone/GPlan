// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystem/GPGA_RadialBurst.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Characters/GPEnemyDummy.h"
#include "Combat/GPProjectile.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"

namespace
{
	// 每例独立创建原生角色与权威 GameMode，不加载项目地图或修改蓝图。
	struct FGPCombatTestWorld
	{
		UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
		UWorld* World;

		FGPCombatTestWorld()
		{
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			World->GetWorldSettings()->DefaultGameMode = AGPGameMode::StaticClass();
			const FURL URL;
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
		}

		~FGPCombatTestWorld()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPDamageTest, "GPlan.Combat.Damage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPDamageTest::RunTest(const FString& Parameters)
{
	FGPCombatTestWorld Scene;
	AGPGameMode* Mode = Scene.World->GetAuthGameMode<AGPGameMode>();
	AGPEnemyDummy* Target = Scene.World->SpawnActor<AGPEnemyDummy>();
	if (!TestNotNull(TEXT("权威模式"), Mode) || !TestNotNull(TEXT("靶子"), Target)) { return false; }
	UAbilitySystemComponent* ASC = Target->GetAbilitySystemComponent();
	if (!TestTrue(TEXT("靶子已初始化"), ASC && ASC->GetAvatarActor() == Target)) { return false; }

	// 只在测试中构造与 GE_Damage 相同的输入，实际结算走 AttributeSet、角色和 GameMode。
	UGameplayEffect* Effect = NewObject<UGameplayEffect>();
	Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo& Modifier = Effect->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UGPAttributeSet::GetDamageAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Caller;
	Caller.DataTag = GPGameplayTags::Data_Damage;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);

	auto ApplyDamage = [&](float Amount, float ExpectedHP)
	{
		FGameplayEffectSpec Spec(Effect, ASC->MakeEffectContext(), 1.0f);
		Spec.SetSetByCallerMagnitude(GPGameplayTags::Data_Damage, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(Spec);
		TestEqual(FString::Printf(TEXT("投入 %.1f 伤害后的 HP"), Amount), Target->GetHP(), ExpectedHP);
		TestEqual(TEXT("Damage 已消费"), ASC->GetNumericAttribute(UGPAttributeSet::GetDamageAttribute()), 0.0f);
	};

	ApplyDamage(25.f, 75.f);
	ApplyDamage(0.f, 75.f);
	ApplyDamage(-20.f, 75.f);
	ASC->AddLooseGameplayTag(GPGameplayTags::State_Invulnerable, 2);
	ApplyDamage(150.f, 75.f);
	ASC->RemoveLooseGameplayTag(GPGameplayTags::State_Invulnerable);
	ApplyDamage(150.f, 75.f);
	ASC->RemoveLooseGameplayTag(GPGameplayTags::State_Invulnerable);
	ApplyDamage(25.f, 50.f);
	ApplyDamage(25.f, 25.f);
	TestEqual(TEXT("致死前未计数"), Mode->GetFinalKills(), 0);
	ApplyDamage(25.f, 0.f);
	TestTrue(TEXT("第四次有效伤害致死"), Target->IsDead());
	ApplyDamage(150.f, 0.f);
	TestEqual(TEXT("同帧再次致死不重复添加死亡标签"), ASC->GetTagCount(GPGameplayTags::State_Dead), 1);
	TestEqual(TEXT("同帧仅计一次击杀"), Mode->GetFinalKills(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPMaxHPTest, "GPlan.Combat.MaxHP",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPMaxHPTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPCombatTestWorld> Scene = MakeShared<FGPCombatTestWorld>();
	AGPEnemyDummy* Target = Scene->World->SpawnActor<AGPEnemyDummy>();
	if (!TestNotNull(TEXT("靶子"), Target)) { return false; }
	UAbilitySystemComponent* ASC = Target->GetAbilitySystemComponent();
	const FGameplayAttribute MaxHP = UGPAttributeSet::GetMaxHPAttribute();

	UGameplayEffect* Debuff = NewObject<UGameplayEffect>();
	Debuff->DurationPolicy = EGameplayEffectDurationType::HasDuration;
	Debuff->DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(0.1f));
	FGameplayModifierInfo& Modifier = Debuff->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = MaxHP;
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(-40.f));
	const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectToSelf(Debuff, 1.f, ASC->MakeEffectContext());
	TestEqual(TEXT("限时降低上限"), Target->GetMaxHP(), 60.f);
	TestEqual(TEXT("当前生命收敛"), Target->GetHP(), 60.f);
	// 首帧将待处理的计时器激活，下一引擎帧推进至 GE 自然到期。
	Scene->World->Tick(LEVELTICK_All, 0.01f);
	const uint64 StartFrame = GFrameCounter;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Target, ASC, Handle, MaxHP, StartFrame]()
	{
		if (GFrameCounter == StartFrame) { return false; }
		Scene->World->Tick(LEVELTICK_All, 0.2f);
		TestNull(TEXT("限时效果到期"), ASC->GetActiveGameplayEffect(Handle));
		TestEqual(TEXT("到期上限恢复"), Target->GetMaxHP(), 100.f);
		TestEqual(TEXT("到期不回血"), Target->GetHP(), 60.f);

		ASC->SetNumericAttributeBase(MaxHP, 50.f);
		TestEqual(TEXT("直接降低上限也收敛"), Target->GetHP(), 50.f);
		ASC->SetNumericAttributeBase(MaxHP, -1.f);
		TestEqual(TEXT("基础上限至少为 1"), ASC->GetNumericAttributeBase(MaxHP), 1.f);
		TestEqual(TEXT("当前上限至少为 1"), Target->GetMaxHP(), 1.f);
		TestEqual(TEXT("当前生命跟随最低上限"), Target->GetHP(), 1.f);
		ASC->SetNumericAttributeBase(MaxHP, 100.f);
		TestEqual(TEXT("直接提高上限不回血"), Target->GetHP(), 1.f);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPMatchResultTest, "GPlan.Combat.FirstResultWins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPMatchResultTest::RunTest(const FString& Parameters)
{
	for (const bool bKillFirst : { true, false })
	{
		FGPCombatTestWorld Scene;
		AGPGameMode* Mode = Scene.World->GetAuthGameMode<AGPGameMode>();
		APlayerController* Controller = Scene.World->SpawnActor<APlayerController>();
		APawn* Player = Scene.World->SpawnActor<APawn>();
		AActor* Enemy = Scene.World->SpawnActor<AActor>();
		if (!TestTrue(TEXT("单局参与者创建成功"), Mode && Controller && Player && Enemy)) { return false; }
		Controller->Possess(Player);
		Mode->KillsToWin = 1;
		if (bKillFirst) { Mode->NotifyEnemyKilled(Enemy); }
		Mode->NotifyPlayerDied(Player);
		Mode->NotifyEnemyKilled(Enemy);
		bool bWon = false;
		int32 Kills = 0;
		Mode->GetMatchResult(bWon, Kills);
		TestTrue(TEXT("本局已结束"), Mode->IsMatchEnded());
		TestEqual(TEXT("最早有效事件决定胜负"), bWon, bKillFirst);
		TestEqual(TEXT("结算后击杀数冻结"), Kills, bKillFirst ? 1 : 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPProjectileHitTest, "GPlan.Combat.ProjectileHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPProjectileHitTest::RunTest(const FString& Parameters)
{
	FGPCombatTestWorld Scene;
	AGPEnemyDummy* Target = Scene.World->SpawnActor<AGPEnemyDummy>();
	AGPEnemyDummy* Source = Scene.World->SpawnActor<AGPEnemyDummy>(FVector(500, 0, 0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("目标"), Target) || !TestNotNull(TEXT("来源"), Source)) { return false; }

	// 注入碰撞委托，覆盖实际 OnHit 的筛选和诊断。物理扫掠另在地图验证。
	auto Hit = [](AGPProjectile* Projectile, AActor* Actor)
	{
		USphereComponent* Collision = Projectile->BulletCollision;
		Collision->OnComponentHit.Broadcast(Collision, Actor, nullptr, FVector::ZeroVector, FHitResult());
	};
	AGPProjectile* Shot = Scene.World->SpawnActor<AGPProjectile>();
	if (!TestNotNull(TEXT("自碰撞弹丸"), Shot)) { return false; }
	Shot->SetInstigator(Source);
	Hit(Shot, Source);
	TestTrue(TEXT("忽略发射者且不消耗弹丸"), IsValid(Shot));
	TestEqual(TEXT("发射者不受伤"), Source->GetHP(), 100.f);
	Hit(Shot, Scene.World->GetWorldSettings());
	TestFalse(TEXT("命中无 ASC 物体销毁"), IsValid(Shot));

	Shot = Scene.World->SpawnActor<AGPProjectile>();
	if (!TestNotNull(TEXT("缺少来源的弹丸"), Shot)) { return false; }
	AddExpectedMessagePlain(TEXT("没有 Source ASC"), ELogVerbosity::Warning);
	Hit(Shot, Target);
	TestFalse(TEXT("缺少来源时销毁"), IsValid(Shot));
	Shot = Scene.World->SpawnActor<AGPProjectile>();
	if (!TestNotNull(TEXT("缺少 GE 的弹丸"), Shot)) { return false; }
	Shot->SetInstigator(Source);
	AddExpectedMessagePlain(TEXT("未配置 DamageEffectClass"), ELogVerbosity::Warning);
	Hit(Shot, Target);
	TestFalse(TEXT("缺少 GE 时销毁"), IsValid(Shot));
	TestEqual(TEXT("配置不全不扣血"), Target->GetHP(), 100.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRadialDirectionTest, "GPlan.Combat.RadialDirections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRadialDirectionTest::RunTest(const FString& Parameters)
{
	for (const int32 Count : { 1, 4, 24 })
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector Direction = UGPGA_RadialBurst::GetProjectileDirection(Index, Count);
			const FVector Expected = FRotator(0.0, Index * (360.0 / Count), 0.0).Vector();
			TestTrue(FString::Printf(TEXT("%d 发中第 %d 发水平等分"), Count, Index + 1), Direction.Equals(Expected, 1.e-5));
		}
	}
	return true;
}

#endif
