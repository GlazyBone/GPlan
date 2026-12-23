// Copyright GPlan Project. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/GPEnemyAIController.h"
#include "Characters/GPEnemyCharacter.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPProjectile.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyFireWindowTest, "GPlan.AI.FireWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPEnemyFireWindowTest::RunTest(const FString& Parameters)
{
	auto CanFire = [](float Distance, float Speed)
	{
		return AGPEnemyAIController::IsInFiringWindow(Distance, 600.f, 100.f, Speed);
	};
	TestTrue(TEXT("停止距离内站定可射击"), CanFire(599.f, 0.f));
	TestTrue(TEXT("滞回区可射击"), CanFire(650.f, 0.f));
	TestTrue(TEXT("恢复临界点可射击"), CanFire(700.f, 10.f));
	TestFalse(TEXT("超过恢复距离禁射"), CanFire(701.f, 0.f));
	TestFalse(TEXT("移动中禁射"), CanFire(600.f, 11.f));
	
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyShotTest, "GPlan.AI.ShotAndCover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPEnemyShotTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	World->GetWorldSettings()->DefaultGameMode = AGPGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	// 用查询碰撞构造枪口薄墙、远端掩体与玩家碰撞响应。
	auto MakeBox = [World](const FVector& Location, const FVector& Extent)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Box->RegisterComponent();
		Box->SetWorldLocation(Location);
		return Actor;
	};
	AActor* Shooter = MakeBox(FVector::ZeroVector, FVector(20.f));
	AActor* Target = MakeBox(FVector(1000, 0, 0), FVector(30.f));
	AActor* Wall = MakeBox(FVector(50, 0, 0), FVector(5, 80, 80));
	AActor* Weapon = World->SpawnActor<AActor>();
	const FVector Muzzle(100, 0, 0);
	const FVector Aim(1000, 0, 0);
	TestFalse(TEXT("枪口伸过薄墙禁射"), AGPEnemyAIController::HasClearShot(Shooter, Weapon, Target, Muzzle, Aim));
	Wall->SetActorLocation(FVector(500, 0, 0));
	TestFalse(TEXT("枪口至目标有掩体禁射"), AGPEnemyAIController::HasClearShot(Shooter, Weapon, Target, Muzzle, Aim));
	Wall->Destroy();
	TestTrue(TEXT("射线命中目标允许射击"), AGPEnemyAIController::HasClearShot(Shooter, Weapon, Target, Muzzle, Aim));
	CastChecked<UBoxComponent>(Target->GetRootComponent())->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	TestTrue(TEXT("目标忽略 Visibility 时无阻挡仍允许射击"), AGPEnemyAIController::HasClearShot(Shooter, Weapon, Target, Muzzle, Aim));
	TestFalse(TEXT("零方向禁射"), AGPEnemyAIController::HasClearShot(Shooter, Weapon, Target, Muzzle, Muzzle));

	// 原生武器使用测试弹丸类，验证一次调用只生成一颗。
	AGPEnemyAIController* EmptyController = World->SpawnActor<AGPEnemyAIController>();
	if (TestNotNull(TEXT("空控制器"), EmptyController)) { TestFalse(TEXT("无目标禁射"), EmptyController->TryFireAtTarget()); }
	AGPWeaponBase* Gun = World->SpawnActor<AGPWeaponBase>();
	FClassProperty* ProjectileClass = FindFProperty<FClassProperty>(AGPWeaponBase::StaticClass(), TEXT("ProjectileClass"));
	if (TestNotNull(TEXT("武器"), Gun) && TestNotNull(TEXT("弹丸类属性"), ProjectileClass))
	{
		ProjectileClass->SetObjectPropertyValue_InContainer(Gun, AGPProjectile::StaticClass());
		auto CountProjectiles = [World]()
		{
			int32 Count = 0;
			for (TActorIterator<AGPProjectile> It(World); It; ++It) { ++Count; }
			return Count;
		};
		const int32 Before = CountProjectiles();
		TestTrue(TEXT("单次发射成功"), Gun->FireSingleAt(FVector(0, 500, 0), FVector::ForwardVector));
		TestEqual(TEXT("仅生成一颗"), CountProjectiles(), Before + 1);
		TestFalse(TEXT("零方向生成失败"), Gun->FireSingleAt(FVector::ZeroVector, FVector::ZeroVector));
		TestEqual(TEXT("失败不生成"), CountProjectiles(), Before + 1);

		// 注入已生成的武器，检查死亡和退出都能释放，重复清理安全。
		AGPEnemyCharacter* Enemy = World->SpawnActor<AGPEnemyCharacter>(FVector(2000, 2000, 0), FRotator::ZeroRotator);
		if (TestNotNull(TEXT("装备测试敌人"), Enemy))
		{
			Enemy->GetWeaponComponent()->CurrentWeapon = Gun;
			Enemy->HandleDeath(nullptr, nullptr);
			TestNull(TEXT("死亡清空武器引用"), Enemy->GetWeaponComponent()->GetCurrentWeapon());
			TestFalse(TEXT("死亡销毁武器"), IsValid(Gun));
			Enemy->GetWeaponComponent()->ReleaseWeapon();
		}
		AGPEnemyCharacter* Other = World->SpawnActor<AGPEnemyCharacter>(FVector(3000, 2000, 0), FRotator::ZeroRotator);
		AGPWeaponBase* OtherGun = World->SpawnActor<AGPWeaponBase>();
		if (TestTrue(TEXT("退出测试对象"), Other && OtherGun))
		{
			Other->GetWeaponComponent()->CurrentWeapon = OtherGun;
			Other->Destroy();
			TestFalse(TEXT("退出销毁武器"), IsValid(OtherGun));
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
