// Copyright GPlan Project. All Rights Reserved.

#include "Tests/GPStoryTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "Characters/GPPlayerCharacter.h"
#include "Framework/GPPlayerController.h"
#include "UI/GPCombatHUD.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponTrace.h"
#include "Combat/GPDamage.h"
#include "Characters/GPEnemyCharacter.h"
#include "Characters/GPEnemyDummy.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Components/CapsuleComponent.h"
#include "Engine/TriggerBox.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "DummyViewport.h"
#include "Misc/ScopeExit.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/GPGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayAbilitySpec.h"
#include "Misc/AutomationTest.h"
#include "TimerManager.h"

namespace
{
	struct FGPWeaponTestWorld
	{
		UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
		UWorld* World;

		FGPWeaponTestWorld()
		{
			Instance->InitializeStandalone();
			World = Instance->GetWorld();
			World->GetWorldSettings()->DefaultGameMode = AGPGameMode::StaticClass();
			const FURL URL;
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
		}

		~FGPWeaponTestWorld()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPIndependentBurstTest, "GPlan.Weapon.IndependentBurst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPIndependentBurstTest::RunTest(const FString& Parameters)
{
	FGPWeaponTestWorld Scene;
	APlayerController* Controller = Scene.World->SpawnActor<APlayerController>();
	AGPPlayerCharacter* Player = Scene.World->SpawnActor<AGPPlayerCharacter>(FVector(0, 0, 200), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("测试玩家和控制器"), Controller && Player)) { return false; }
	Controller->Possess(Player);
	UGPWeaponComponent* Weapons = Player->FindComponentByClass<UGPWeaponComponent>();
	if (!TestNotNull(TEXT("武器组件"), Weapons)) { return false; }
	TestNull(TEXT("玩家没有手持枪"), Weapons->GetCurrentWeapon());
	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	if (!TestNotNull(TEXT("玩家 ASC"), ASC)) { return false; }
	int32 Commits = 0;
	const FDelegateHandle Listener = ASC->AbilityCommittedCallbacks.AddLambda([&Commits](UGameplayAbility*) { ++Commits; });
	const FGameplayAbilitySpecHandle Missing = ASC->GiveAbility(FGameplayAbilitySpec(UGPTestUnconfiguredRadialBurst::StaticClass(), 1));
	AddExpectedMessagePlain(TEXT("环射弹丸类或伤害配置无效"), ELogVerbosity::Warning);
	ASC->TryActivateAbility(Missing);
	TestEqual(TEXT("缺配置不提交技能或冷却"), Commits, 0);
	const FGameplayAbilitySpecHandle InvalidDamage = ASC->GiveAbility(FGameplayAbilitySpec(UGPTestInvalidDamageRadialBurst::StaticClass(), 1));
	AddExpectedMessagePlain(TEXT("环射弹丸类或伤害配置无效"), ELogVerbosity::Warning);
	ASC->TryActivateAbility(InvalidDamage);
	TestEqual(TEXT("负伤害不提交技能或冷却"), Commits, 0);
	int32 Count = 0;
	for (TActorIterator<AGPProjectile> It(Scene.World); It; ++It) { ++Count; }
	TestEqual(TEXT("缺配置不生成弹丸"), Count, 0);

	const FGameplayAbilitySpecHandle Valid = ASC->GiveAbility(FGameplayAbilitySpec(UGPTestRadialBurst::StaticClass(), 1));
	TestTrue(TEXT("无枪时激活环射"), ASC->TryActivateAbility(Valid));
	TestEqual(TEXT("有效技能提交一次"), Commits, 1);
	Count = 0;
	for (TActorIterator<AGPProjectile> It(Scene.World); It; ++It)
	{
		++Count;
		TestEqual(TEXT("技能伤害"), It->Damage, 37.0f);
		TestTrue(TEXT("技能 Owner 为施法者"), It->GetOwner() == Player);
		TestTrue(TEXT("技能 Instigator 为施法者"), It->GetInstigator() == Player);
	}
	TestEqual(TEXT("生成配置数量"), Count, 4);
	ASC->AbilityCommittedCallbacks.Remove(Listener);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponOwnershipTest, "GPlan.Weapon.Ownership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponOwnershipTest::RunTest(const FString& Parameters)
{
	FGPWeaponTestWorld Scene;
	AGPPlayerCharacter* Player = Scene.World->SpawnActorDeferred<AGPPlayerCharacter>(
		AGPPlayerCharacter::StaticClass(), FTransform(FVector(0, 0, 200)));
	if (!TestNotNull(TEXT("玩家"), Player)) { return false; }
	UGPWeaponComponent* Weapons = Player->FindComponentByClass<UGPWeaponComponent>();
	if (!TestNotNull(TEXT("组件"), Weapons)) { return false; }

	// 临时骨骼网格的挂点用于测试实际 AttachToComponent，无需加载项目资产。
	USkeletalMesh* Mesh = NewObject<USkeletalMesh>();
	USkeletalMeshSocket* Socket = NewObject<USkeletalMeshSocket>(Mesh);
	Socket->SocketName = Weapons->AttachSocketName;
	Socket->BoneName = TEXT("TestBone");
	Mesh->GetMeshOnlySocketList().Add(Socket);
	Player->GetMesh()->SetSkeletalMesh(Mesh);
	Weapons->DefaultWeaponClass = AGPTestPistol::StaticClass();
	Weapons->AdditionalStartupWeapons = { nullptr, AGPTestPistol::StaticClass(), AGPWeaponBase::StaticClass(), AGPTestShotgun::StaticClass() };
	Player->FinishSpawning(FTransform(FVector(0, 0, 200)));

	TestTrue(TEXT("默认手枪入槽"), Weapons->HasWeapon(EGPWeaponType::Pistol));
	TestTrue(TEXT("额外步枪入槽"), Weapons->HasWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("额外霰弹枪入槽"), Weapons->HasWeapon(EGPWeaponType::Shotgun));
	AGPTestPistol* Pistol = Cast<AGPTestPistol>(Weapons->GetCurrentWeapon());
	if (!TestNotNull(TEXT("默认手枪已挂接"), Pistol)) { return false; }
	TestFalse(TEXT("重复授予不覆盖"), Weapons->GiveWeapon(AGPWeaponBase::StaticClass()));
	TestFalse(TEXT("空类不授予"), Weapons->GiveWeapon(nullptr));
	EGPWeaponType Target = EGPWeaponType::Pistol;
	TestTrue(TEXT("正向选择"), Weapons->FindCycleTarget(true, Target));
	TestTrue(TEXT("正向为步枪"), Target == EGPWeaponType::Rifle);
	TestTrue(TEXT("反向绕回"), Weapons->FindCycleTarget(false, Target));
	TestTrue(TEXT("反向为霰弹枪"), Target == EGPWeaponType::Shotgun);
	Pistol->StartFire();
	const FTimerHandle Timer = Pistol->GetFireTimerForTest();
	TestTrue(TEXT("旧枪连射计时已启动"), Scene.World->GetTimerManager().IsTimerActive(Timer));
	TestFalse(TEXT("同枪无操作"), Weapons->TryEquipWeapon(EGPWeaponType::Pistol));
	const FName SocketName = Weapons->AttachSocketName;
	Weapons->AttachSocketName = TEXT("MissingSocket");
	AddExpectedMessagePlain(TEXT("未找到武器挂点"), ELogVerbosity::Warning);
	TestFalse(TEXT("挂点失败"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("失败保留旧枪"), Weapons->GetCurrentWeapon() == Pistol);
	TestTrue(TEXT("失败保留连射"), Scene.World->GetTimerManager().IsTimerActive(Timer));
	Weapons->AttachSocketName = SocketName;
	TestTrue(TEXT("成功切换步枪"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestFalse(TEXT("旧枪已销毁"), IsValid(Pistol));
	TestFalse(TEXT("旧枪计时已停止"), Scene.World->GetTimerManager().IsTimerActive(Timer));
	TestTrue(TEXT("步枪正向选霰弹枪"), Weapons->FindCycleTarget(true, Target) && Target == EGPWeaponType::Shotgun);
	TestTrue(TEXT("装备霰弹枪"), Weapons->TryEquipWeapon(EGPWeaponType::Shotgun));
	TestTrue(TEXT("正向绕回手枪"), Weapons->FindCycleTarget(true, Target) && Target == EGPWeaponType::Pistol);
	Weapons->ClearWeapons();
	TestTrue(TEXT("仅授予步枪"), Weapons->GiveWeapon(AGPWeaponBase::StaticClass()));
	TestTrue(TEXT("单枪装备"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestFalse(TEXT("未持有不可装备"), Weapons->TryEquipWeapon(EGPWeaponType::Pistol));
	TestFalse(TEXT("单枪正向无目标"), Weapons->FindCycleTarget(true, Target));
	TestFalse(TEXT("单枪反向无目标"), Weapons->FindCycleTarget(false, Target));
	Weapons->ClearWeapons();
	Weapons->GiveWeapon(AGPTestPistol::StaticClass());
	Weapons->GiveWeapon(AGPTestShotgun::StaticClass());
	TestTrue(TEXT("装备手枪"), Weapons->TryEquipWeapon(EGPWeaponType::Pistol));
	// 仅模拟客户端本地角色，验证两个 C++ 写入口；此处不涉及 RPC 与复制。
	const ENetRole SavedRole = Player->GetLocalRole();
	Player->SetRole(ROLE_AutonomousProxy);
	TestFalse(TEXT("客户端不能自行授予步枪"), Weapons->GiveWeapon(AGPWeaponBase::StaticClass()));
	TestFalse(TEXT("客户端不能自行装备已持有的霰弹枪"), Weapons->TryEquipWeapon(EGPWeaponType::Shotgun));
	Player->SetRole(SavedRole);
	TestFalse(TEXT("未创建步枪槽"), Weapons->HasWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("仍装备手枪"), IsValid(Cast<AGPTestPistol>(Weapons->GetCurrentWeapon())));
	TestTrue(TEXT("正向跳过空步枪槽"), Weapons->FindCycleTarget(true, Target) && Target == EGPWeaponType::Shotgun);
	TestTrue(TEXT("反向绕到霰弹枪"), Weapons->FindCycleTarget(false, Target) && Target == EGPWeaponType::Shotgun);
	TestTrue(TEXT("装备霰弹枪"), Weapons->TryEquipWeapon(EGPWeaponType::Shotgun));
	TestTrue(TEXT("反向跳过空步枪槽"), Weapons->FindCycleTarget(false, Target) && Target == EGPWeaponType::Pistol);
	Weapons->ClearWeapons();
	Weapons->GiveWeapon(AGPTestPistol::StaticClass());
	Weapons->GiveWeapon(AGPTestStaticRifle::StaticClass());
	if (!TestTrue(TEXT("重新装备手枪"), Weapons->TryEquipWeapon(EGPWeaponType::Pistol))) { return false; }
	Pistol = CastChecked<AGPTestPistol>(Weapons->GetCurrentWeapon());
	Pistol->StartFire();
	const FTimerHandle RollbackTimer = Pistol->GetFireTimerForTest();
	AddExpectedMessagePlain(TEXT("武器附着失败"), ELogVerbosity::Warning);
	TestFalse(TEXT("候选枪实际挂接失败"), Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("挂接失败保留手枪"), Weapons->GetCurrentWeapon() == Pistol);
	TestTrue(TEXT("挂接失败保留计时"), Scene.World->GetTimerManager().IsTimerActive(RollbackTimer));
	int32 FailedCandidates = 0;
	for (TActorIterator<AGPTestStaticRifle> It(Scene.World); It; ++It) { ++FailedCandidates; }
	TestEqual(TEXT("失败候选已销毁"), FailedCandidates, 0);
	Weapons->ClearWeapons();
	Weapons->ClearWeapons();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponInputTest, "GPlan.Weapon.InputAndNotification",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponInputTest::RunTest(const FString& Parameters)
{
	FGPWeaponTestWorld Scene;
	AGPPlayerController* Controller = Scene.World->SpawnActor<AGPPlayerController>();
	AGPPlayerCharacter* Player = Scene.World->SpawnActorDeferred<AGPPlayerCharacter>(
		AGPPlayerCharacter::StaticClass(), FTransform(FVector(0, 0, 200)));
	if (!TestTrue(TEXT("创建玩家和控制器"), Controller && Player)) { return false; }
	UGPWeaponComponent* Weapons = Player->FindComponentByClass<UGPWeaponComponent>();
	if (!TestNotNull(TEXT("武器组件"), Weapons)) { return false; }
	USkeletalMesh* Mesh = NewObject<USkeletalMesh>();
	USkeletalMeshSocket* Socket = NewObject<USkeletalMeshSocket>(Mesh);
	Socket->SocketName = Weapons->AttachSocketName;
	Socket->BoneName = TEXT("TestBone");
	Mesh->GetMeshOnlySocketList().Add(Socket);
	Player->GetMesh()->SetSkeletalMesh(Mesh);
	Weapons->DefaultWeaponClass = AGPTestPistol::StaticClass();
	Weapons->AdditionalStartupWeapons = { AGPWeaponBase::StaticClass(), AGPTestShotgun::StaticClass() };
	UGPTestWeaponListener* Listener = NewObject<UGPTestWeaponListener>();
	Listener->Component = Weapons;
	Weapons->OnWeaponChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordWeaponChanged);
	Player->FinishSpawning(FTransform(FVector(0, 0, 200)));
	TestEqual(TEXT("默认装备广播一次"), Listener->Count, 1);
	TestTrue(TEXT("默认广播为当前枪"), Listener->bCurrentMatched && Listener->LastWeapon == Weapons->GetCurrentWeapon());
	Controller->Possess(Player);
	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	if (!TestNotNull(TEXT("玩家 ASC"), ASC)) { return false; }

	// 检查可选输入的实际绑定及触发阶段，再调用同一回调验证连续滚动。
	Controller->SelectPistolAction = NewObject<UInputAction>(Controller);
	Controller->SelectRifleAction = NewObject<UInputAction>(Controller);
	Controller->SelectShotgunAction = NewObject<UInputAction>(Controller);
	Controller->CycleWeaponAction = NewObject<UInputAction>(Controller);
	Controller->CycleWeaponAction->ValueType = EInputActionValueType::Axis1D;
	UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Controller);
	Controller->InputComponent = Input;
	Controller->SetupInputComponent();
	auto HasBinding = [Input](const UInputAction* Action, ETriggerEvent Event)
	{
		return Input->GetActionEventBindings().ContainsByPredicate([Action, Event](const auto& Binding)
		{
			return Binding->GetAction() == Action && Binding->GetTriggerEvent() == Event;
		});
	};
	TestTrue(TEXT("手枪 Started"), HasBinding(Controller->SelectPistolAction, ETriggerEvent::Started));
	TestTrue(TEXT("步枪 Started"), HasBinding(Controller->SelectRifleAction, ETriggerEvent::Started));
	TestTrue(TEXT("霰弹枪 Started"), HasBinding(Controller->SelectShotgunAction, ETriggerEvent::Started));
	TestTrue(TEXT("滚轮 Triggered"), HasBinding(Controller->CycleWeaponAction, ETriggerEvent::Triggered));
	Controller->SelectRifleAction = nullptr;
	UEnhancedInputComponent* PartialInput = NewObject<UEnhancedInputComponent>(Controller);
	Controller->InputComponent = PartialInput;
	Controller->SetupInputComponent();
	TestEqual(TEXT("缺一项 IA 仍绑定其余三项"), PartialInput->GetActionEventBindings().Num(), 3);
	Controller->Input_CycleWeapon(FInputActionValue(1.f));
	TestEqual(TEXT("正向切换广播"), Listener->Count, 2);
	TestTrue(TEXT("正向选步枪"), Weapons->GetCurrentWeapon()->GetWeaponType() == EGPWeaponType::Rifle);
	Controller->Input_CycleWeapon(FInputActionValue(1.f));
	TestTrue(TEXT("连续帧正向选霰弹枪"), Weapons->GetCurrentWeapon()->GetWeaponType() == EGPWeaponType::Shotgun);
	Controller->Input_CycleWeapon(FInputActionValue(-1.f));
	TestTrue(TEXT("反向选步枪"), Weapons->GetCurrentWeapon()->GetWeaponType() == EGPWeaponType::Rifle);
	Controller->Input_CycleWeapon(FInputActionValue(0.f));
	Controller->Input_SelectRifle();
	TestEqual(TEXT("零和同枪不广播"), Listener->Count, 4);
	Controller->Input_SelectPistol();
	AGPTestPistol* Pistol = Cast<AGPTestPistol>(Weapons->GetCurrentWeapon());
	if (!TestNotNull(TEXT("手枪已装备"), Pistol)) { return false; }
	Player->SetIsAiming(true);
	Controller->Input_StartFire();
	const FTimerHandle PistolTimer = Pistol->GetFireTimerForTest();
	TestTrue(TEXT("连射计时启动"), Scene.World->GetTimerManager().IsTimerActive(PistolTimer));
	// 模拟 BP_PlayerProjectile 的对象通道。让在途枪弹位于 +X，真实掩体挡住 -X。
	AGPProjectile* InFlight = nullptr;
	for (TActorIterator<AGPProjectile> It(Scene.World); It; ++It)
	{
		if (It->GetOwner() == Pistol) { InFlight = *It; break; }
	}
	if (!TestNotNull(TEXT("连射首发弹丸仍在场"), InFlight)) { return false; }
	InFlight->BulletCollision->SetCollisionObjectType(ECC_GameTraceChannel2);
	InFlight->SetActorLocation(Player->GetActorLocation() + FVector(55, 0, 0));
	AActor* Cover = Scene.World->SpawnActor<AActor>();
	UBoxComponent* Wall = NewObject<UBoxComponent>(Cover);
	Cover->SetRootComponent(Wall);
	Wall->SetBoxExtent(FVector(5, 10, 10));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
	Wall->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Wall->RegisterComponent();
	Wall->SetWorldLocation(Player->GetActorLocation() - FVector(80, 0, 0));
	const FGameplayAbilitySpecHandle Burst = ASC->GiveAbility(FGameplayAbilitySpec(UGPTestLongRadialBurst::StaticClass(), 1));
	TestTrue(TEXT("激活环射"), ASC->TryActivateAbility(Burst));
	int32 BurstCount = 0;
	for (TActorIterator<AGPProjectile> It(Scene.World); It; ++It)
	{
		if (It->GetOwner() != Player) { continue; }
		++BurstCount;
		TestTrue(TEXT("不能穿过负 X 方向的墙出弹"), It->GetActorLocation().X > Player->GetActorLocation().X - 1.0f);
	}
	TestEqual(TEXT("四向环射仅被墙挡住一颗，枪弹不挡环射"), BurstCount, 3);
	TestTrue(TEXT("环射不清除连射弹丸"), IsValid(InFlight));
	TestTrue(TEXT("环射施法中"), ASC->HasMatchingGameplayTag(GPGameplayTags::State_RadialBursting));
	TestTrue(TEXT("环射不停止连射"), Scene.World->GetTimerManager().IsTimerActive(PistolTimer));
	const FName SocketName = Weapons->AttachSocketName;
	Weapons->AttachSocketName = TEXT("MissingSocket");
	AddExpectedMessagePlain(TEXT("未找到武器挂点"), ELogVerbosity::Warning);
	Controller->Input_SelectShotgun();
	TestTrue(TEXT("失败保留手枪和连射"), Weapons->GetCurrentWeapon() == Pistol && Scene.World->GetTimerManager().IsTimerActive(PistolTimer));
	TestEqual(TEXT("失败不广播"), Listener->Count, 5);
	Weapons->AttachSocketName = SocketName;

	// 环射施法标签存在期间仍可切换，成功后保留瞄准并清除持续开火意图。
	Controller->Input_SelectShotgun();
	AGPTestShotgun* Shotgun = Cast<AGPTestShotgun>(Weapons->GetCurrentWeapon());
	if (!TestNotNull(TEXT("环射中可切霰弹枪"), Shotgun)) { return false; }
	TestFalse(TEXT("旧枪停止"), Scene.World->GetTimerManager().IsTimerActive(PistolTimer));
	TestTrue(TEXT("保留瞄准"), Player->IsAiming());
	TestFalse(TEXT("新枪不自动连射"), Scene.World->GetTimerManager().IsTimerActive(Shotgun->GetFireTimerForTest()));
	TestEqual(TEXT("成功切换广播一次"), Listener->Count, 6);
	TestTrue(TEXT("回调读取到当前枪"), Listener->bCurrentMatched && Listener->LastWeapon == Shotgun);

	// 用真实 GAS 标签变化驱动 Dash 禁射与恢复路径。
	Controller->Input_StartFire();
	const FTimerHandle ShotgunTimer = Shotgun->GetFireTimerForTest();
	TestTrue(TEXT("再次按下恢复连射"), Scene.World->GetTimerManager().IsTimerActive(ShotgunTimer));
	ASC->AddLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	TestFalse(TEXT("Dash 停火"), Scene.World->GetTimerManager().IsTimerActive(ShotgunTimer));
	Controller->Input_SelectPistol();
	TestTrue(TEXT("Dash 拒绝切换"), Weapons->GetCurrentWeapon() == Shotgun);
	TestEqual(TEXT("Dash 不广播"), Listener->Count, 6);
	ASC->RemoveLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	TestTrue(TEXT("普通 Dash 结束恢复按住射击"), Scene.World->GetTimerManager().IsTimerActive(Shotgun->GetFireTimerForTest()));
	Controller->Input_SelectPistol();
	ASC->AddLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	ASC->RemoveLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	Pistol = Cast<AGPTestPistol>(Weapons->GetCurrentWeapon());
	if (!TestNotNull(TEXT("切回手枪"), Pistol)) { return false; }
	TestFalse(TEXT("切枪后 Dash 结束不恢复旧意图"), Scene.World->GetTimerManager().IsTimerActive(Pistol->GetFireTimerForTest()));
	Controller->Input_StartFire();
	TestTrue(TEXT("再次按下可开火"), Scene.World->GetTimerManager().IsTimerActive(Pistol->GetFireTimerForTest()));
	Controller->bMatchEnded = true;
	Controller->Input_SelectRifle();
	Controller->bMatchEnded = false;
	Controller->bRestarting = true;
	Controller->Input_SelectRifle();
	Controller->bRestarting = false;
	TestTrue(TEXT("结算和重开拒绝输入"), Weapons->GetCurrentWeapon() == Pistol);
	TestTrue(TEXT("组件入口成功装备"), Weapons->TryEquipWeapon(EGPWeaponType::Shotgun));
	TestEqual(TEXT("组件入口也广播"), Listener->Count, 8);
	Shotgun = CastChecked<AGPTestShotgun>(Weapons->GetCurrentWeapon());
	ASC->AddLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	ASC->RemoveLooseGameplayTag(GPGameplayTags::State_BlockWeaponFire);
	TestFalse(TEXT("组件切换也清除持续射击意图"), Scene.World->GetTimerManager().IsTimerActive(Shotgun->GetFireTimerForTest()));
	Controller->UnPossess();
	TestFalse(TEXT("失去控制拒绝切换"), Player->SelectWeapon(EGPWeaponType::Pistol));
	Controller->Possess(Player);
	Player->HandleDeath(nullptr, nullptr);
	TestFalse(TEXT("死亡拒绝切换"), Player->SelectWeapon(EGPWeaponType::Pistol));
	TestEqual(TEXT("释放和死亡不广播"), Listener->Count, 8);
	Weapons->OnWeaponChanged.RemoveDynamic(Listener, &UGPTestWeaponListener::RecordWeaponChanged);
	return true;
}

namespace
{
	struct FGPAmmoTestScene : FGPWeaponTestWorld
	{
		AGPPlayerController* Controller = nullptr;
		AGPPlayerCharacter* Player = nullptr;
		UGPWeaponComponent* Weapons = nullptr;
		UAbilitySystemComponent* ASC = nullptr;
		uint64 LastFrame = GFrameCounter;

		FGPAmmoTestScene(bool bSingle = false, bool bHitscan = false, bool bAmmo = true)
		{
			Controller = World->SpawnActor<AGPPlayerController>();
			Player = World->SpawnActorDeferred<AGPPlayerCharacter>(
				AGPPlayerCharacter::StaticClass(), FTransform(FVector(0, 0, 200)));
			Weapons = Player->FindComponentByClass<UGPWeaponComponent>();
			USkeletalMesh* Mesh = NewObject<USkeletalMesh>();
			USkeletalMeshSocket* Socket = NewObject<USkeletalMeshSocket>(Mesh);
			Socket->SocketName = Weapons->AttachSocketName;
			Socket->BoneName = TEXT("TestBone");
			Mesh->GetMeshOnlySocketList().Add(Socket);
			Player->GetMesh()->SetSkeletalMesh(Mesh);
			Weapons->bUsePlayerAmmo = bAmmo;
			Weapons->bUsePlayerHitscan = bHitscan;
			Weapons->DefaultWeaponClass = bHitscan || !bAmmo ? AGPTestHitscanRifle::StaticClass()
				: (bSingle ? AGPTestSingleAmmoPistol::StaticClass() : AGPTestAmmoPistol::StaticClass());
			Weapons->AdditionalStartupWeapons = { bHitscan || !bAmmo
				? AGPTestAmmoPistol::StaticClass() : AGPTestAmmoRifle::StaticClass() };
			Player->FinishSpawning(FTransform(FVector(0, 0, 200)));
			Controller->Possess(Player);
			ASC = Player->GetAbilitySystemComponent();
		}

		bool TickFrame()
		{
			if (LastFrame == GFrameCounter) { return false; }
			LastFrame = GFrameCounter;
			World->Tick(LEVELTICK_All, 0.1f);
			return true;
		}

		void CheckAmmo(FAutomationTestBase* Test, const TCHAR* Label, int32 ExpectedMagazine, int32 ExpectedReserve)
		{
			int32 Magazine = -1, Reserve = -1;
			bool bInfinite = false;
			Test->TestTrue(FString(Label) + TEXT(" 查询"), Weapons->GetCurrentAmmo(Magazine, Reserve, bInfinite));
			Test->TestEqual(FString(Label) + TEXT(" 弹匣"), Magazine, ExpectedMagazine);
			Test->TestEqual(FString(Label) + TEXT(" 备弹"), Reserve, ExpectedReserve);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoSlotsTest, "GPlan.Weapon.AmmoSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoSlotsTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene;
	UGPTestWeaponListener* Listener = NewObject<UGPTestWeaponListener>();
	Listener->Component = Scene.Weapons;
	Scene.Weapons->OnAmmoChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
	Scene.CheckAmmo(this, TEXT("初始手枪"), 2, 0);
	TestTrue(TEXT("重复授予失败"), !Scene.Weapons->GiveWeapon(AGPTestAmmoPistol::StaticClass()));
	Scene.Player->StartWeaponFire();
	Scene.Player->StopWeaponFire();
	Scene.CheckAmmo(this, TEXT("成功射击"), 1, 0);
	TestEqual(TEXT("回调读到扣弹"), Listener->LastMagazine, 1);
	TestTrue(TEXT("手枪无限备弹"), Listener->bInfinite);
	Scene.Weapons->RequestReload();
	TestTrue(TEXT("手动开始换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Reloading);
	const int32 Count = Listener->AmmoCount;
	Scene.Weapons->RequestReload();
	TestEqual(TEXT("重复请求无事件"), Listener->AmmoCount, Count);
	Scene.Weapons->AttachSocketName = TEXT("MissingSocket");
	AddExpectedMessagePlain(TEXT("未找到武器挂点"), ELogVerbosity::Warning);
	TestFalse(TEXT("换弹中挂接失败"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("失败保留换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Reloading);
	Scene.Weapons->AttachSocketName = TEXT("weapon_r_socket");
	TestTrue(TEXT("换枪成功"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	TestTrue(TEXT("清除旧换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Idle);
	Scene.CheckAmmo(this, TEXT("初始步枪"), 3, 2);
	AGPTestAmmoRifle* Rifle = CastChecked<AGPTestAmmoRifle>(Scene.Weapons->GetCurrentWeapon());
	Rifle->SetProjectileForTest(false);
	const int32 BeforeFailure = Listener->AmmoCount;
	Scene.Player->StartWeaponFire();
	Scene.Player->StopWeaponFire();
	Scene.CheckAmmo(this, TEXT("失败射击不扣弹"), 3, 2);
	TestEqual(TEXT("失败射击不广播"), Listener->AmmoCount, BeforeFailure);
	Rifle->SetProjectileForTest(true);
	TestTrue(TEXT("切回手枪"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Pistol));
	Scene.CheckAmmo(this, TEXT("保留手枪弹量"), 1, 0);
	bool bSwitchedDuringSpawn = false;
	const FDelegateHandle SpawnHandle = Scene.World->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateLambda([&](AActor* Actor)
		{
			if (!bSwitchedDuringSpawn && Cast<AGPProjectile>(Actor))
			{
				bSwitchedDuringSpawn = true;
				Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle);
			}
		}));
	Scene.Player->StartWeaponFire();
	Scene.World->RemoveOnActorSpawnedHandler(SpawnHandle);
	TestTrue(TEXT("生成回调中切枪"), bSwitchedDuringSpawn);
	Scene.CheckAmmo(this, TEXT("新枪不扣旧枪弹"), 3, 2);
	TestTrue(TEXT("切回原枪"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Pistol));
	Scene.CheckAmmo(this, TEXT("原枪扣除末发"), 0, 0);
	TestTrue(TEXT("空匣独立请求换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Reloading);
	Scene.Weapons->OnAmmoChanged.RemoveDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoTimerTest, "GPlan.Weapon.AmmoTimers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoTimerTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPAmmoTestScene> Scene = MakeShared<FGPAmmoTestScene>(true);
	UGPTestWeaponListener* Listener = NewObject<UGPTestWeaponListener>();
	Listener->Component = Scene->Weapons;
	Scene->Weapons->OnAmmoChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
	Scene->Player->StartWeaponFire();
	Scene->Weapons->OnAmmoChanged.RemoveDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
	TestEqual(TEXT("末发与立即开始的换弹只推送一次最终状态"), Listener->AmmoCount, 1);
	TestTrue(TEXT("末发通知时可直接读取空匣与换弹中"), Listener->LastMagazine == 0 && Listener->LastReloadState == EGPReloadState::Reloading);
	AGPTestSingleAmmoPistol* Pistol = CastChecked<AGPTestSingleAmmoPistol>(Scene->Weapons->GetCurrentWeapon());
	Scene->CheckAmmo(this, TEXT("首发末发"), 0, 0);
	TestTrue(TEXT("空匣自动换弹"), Scene->Weapons->GetReloadState() == EGPReloadState::Reloading);
	TestFalse(TEXT("首发停火后不重建连射计时"), Scene->World->GetTimerManager().IsTimerActive(Pistol->GetFireTimerForTest()));
	int32 Step = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Step]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		++Step;
		if (Step == 10)
		{
			// 持续按住使换弹完成后立即打出下一发。
			Scene->CheckAmmo(this, TEXT("完成后续射"), 0, 0);
			TestTrue(TEXT("下一次自动换弹"), Scene->Weapons->GetReloadState() == EGPReloadState::Reloading);
			Scene->Player->StopWeaponFire();
		}
		if (Step == 21)
		{
			Scene->CheckAmmo(this, TEXT("松开后完成不续射"), 1, 0);
			TestTrue(TEXT("换弹完成"), Scene->Weapons->GetReloadState() == EGPReloadState::Idle);
			Scene->Weapons->TryEquipWeapon(EGPWeaponType::Rifle);
			Scene->Player->StartWeaponFire();
			Scene->Player->StopWeaponFire();
			Scene->Weapons->RequestReload();
		}
		if (Step == 32)
		{
			Scene->CheckAmmo(this, TEXT("有限备弹只转移缺口"), 3, 1);
			Scene->Player->StartWeaponFire();
		}
		if (Step == 39)
		{
			Scene->Player->StopWeaponFire();
			Scene->Weapons->RequestReload();
		}
		if (Step == 50)
		{
			Scene->CheckAmmo(this, TEXT("不足备弹装填"), 1, 0);
			Scene->Player->StartWeaponFire();
			Scene->Player->StopWeaponFire();
			Scene->Weapons->RequestReload();
			TestTrue(TEXT("无备弹不排队"), Scene->Weapons->GetReloadState() == EGPReloadState::Idle);
			Scene->CheckAmmo(this, TEXT("备弹耗尽"), 0, 0);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoSkillsTest, "GPlan.Weapon.AmmoSkills",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoSkillsTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPAmmoTestScene> QFirst = MakeShared<FGPAmmoTestScene>();
	const TSharedRef<FGPAmmoTestScene> DashFirst = MakeShared<FGPAmmoTestScene>();
	auto Start = [this](const TSharedRef<FGPAmmoTestScene>& Scene)
	{
		Scene->Player->StartWeaponFire();
		Scene->Player->StopWeaponFire();
		Scene->Weapons->RequestReload();
		const FGameplayAbilitySpecHandle Q = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestLongRadialBurst::StaticClass(), 1));
		const FGameplayAbilitySpecHandle Dash = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestDodge::StaticClass(), 1));
		TestTrue(TEXT("换弹中激活 Q"), Scene->ASC->TryActivateAbility(Q));
		TestTrue(TEXT("Q 中断换弹"), Scene->Weapons->GetReloadState() == EGPReloadState::Waiting);
		TestTrue(TEXT("激活 Dash"), Scene->ASC->TryActivateAbility(Dash));
		TestEqual(TEXT("两个来源叠加"), Scene->ASC->GetTagCount(GPGameplayTags::State_BlockWeaponReload), 2);
		Scene->Weapons->RequestReload();
		return TPair<FGameplayAbilitySpecHandle, FGameplayAbilitySpecHandle>(Q, Dash);
	};
	const auto QHandles = Start(QFirst);
	const auto DHandles = Start(DashFirst);
	DashFirst->Player->StartWeaponFire();
	int32 Step = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, QFirst, DashFirst, QHandles, DHandles, Step]() mutable
	{
		if (!QFirst->TickFrame() || !DashFirst->TickFrame()) { return false; }
		++Step;
		if (Step == 9)
		{
			QFirst->CheckAmmo(this, TEXT("原计时到期不转弹"), 1, 0);
			DashFirst->CheckAmmo(this, TEXT("重叠期间不转弹"), 1, 0);
			QFirst->ASC->CancelAbilityHandle(QHandles.Key);
			DashFirst->ASC->CancelAbilityHandle(DHandles.Value);
			TestTrue(TEXT("Q 先结束仍等待 Dash"), QFirst->Weapons->GetReloadState() == EGPReloadState::Waiting);
			TestTrue(TEXT("Dash 先结束仍等待 Q"), DashFirst->Weapons->GetReloadState() == EGPReloadState::Waiting);
			TestEqual(TEXT("仅剩一个来源"), DashFirst->ASC->GetTagCount(GPGameplayTags::State_BlockWeaponReload), 1);
			QFirst->ASC->CancelAbilityHandle(QHandles.Value);
			TestTrue(TEXT("最后来源解除开始完整换弹"), QFirst->Weapons->GetReloadState() == EGPReloadState::Reloading);
		}
		if (Step == 11)
		{
			DashFirst->CheckAmmo(this, TEXT("Dash 结束后 Q 中恢复射击"), 0, 0);
			DashFirst->Player->StopWeaponFire();
			DashFirst->ASC->CancelAbilityHandle(DHandles.Key);
			TestTrue(TEXT("反向顺序开始换弹"), DashFirst->Weapons->GetReloadState() == EGPReloadState::Reloading);
		}
		if (Step == 15)
		{
			QFirst->CheckAmmo(this, TEXT("重新计时尚未结束"), 1, 0);
			DashFirst->CheckAmmo(this, TEXT("反向重新计时"), 0, 0);
		}
		if (Step == 20)
		{
			QFirst->CheckAmmo(this, TEXT("完整换弹完成"), 2, 0);
			DashFirst->CheckAmmo(this, TEXT("反向完整换弹完成"), 2, 0);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoDeferredTest, "GPlan.Weapon.AmmoDeferred",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoDeferredTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPAmmoTestScene> Held = MakeShared<FGPAmmoTestScene>();
	const TSharedRef<FGPAmmoTestScene> Released = MakeShared<FGPAmmoTestScene>();
	const TSharedRef<FGPAmmoTestScene> NoRequest = MakeShared<FGPAmmoTestScene>();
	auto Start = [this](const TSharedRef<FGPAmmoTestScene>& Scene, bool bRequest)
	{
		Scene->Player->StartWeaponFire();
		Scene->Player->StopWeaponFire();
		const FGameplayAbilitySpecHandle Q = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestLongRadialBurst::StaticClass(), 1));
		TestTrue(TEXT("实际激活 Q"), Scene->ASC->TryActivateAbility(Q));
		if (bRequest)
		{
			Scene->Weapons->RequestReload();
			Scene->Weapons->RequestReload();
			TestTrue(TEXT("Q 中 R 等待"), Scene->Weapons->GetReloadState() == EGPReloadState::Waiting);
			Scene->Player->StartWeaponFire();
			Scene->CheckAmmo(this, TEXT("Q 中继续射击至空匣"), 0, 0);
			TestTrue(TEXT("空匣请求合并"), Scene->Weapons->GetReloadState() == EGPReloadState::Waiting);
		}
	};
	Start(Held, true);
	Start(Released, true);
	Start(NoRequest, false);
	int32 Step = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Held, Released, NoRequest, Step]() mutable
	{
		if (!Held->TickFrame() || !Released->TickFrame() || !NoRequest->TickFrame()) { return false; }
		++Step;
		if (Step == 5)
		{
			Released->Player->StopWeaponFire();
			Held->CheckAmmo(this, TEXT("技能期间不补弹"), 0, 0);
		}
		if (Step == 13)
		{
			TestTrue(TEXT("Q 结束开始换弹"), Held->Weapons->GetReloadState() == EGPReloadState::Reloading);
			TestTrue(TEXT("松开不取消换弹"), Released->Weapons->GetReloadState() == EGPReloadState::Reloading);
			NoRequest->CheckAmmo(this, TEXT("有弹无 R 不换弹"), 1, 0);
			TestTrue(TEXT("无请求保持空闲"), NoRequest->Weapons->GetReloadState() == EGPReloadState::Idle);
		}
		if (Step == 24)
		{
			Released->CheckAmmo(this, TEXT("松开后不续射"), 2, 0);
			TestTrue(TEXT("松开后换弹完成"), Released->Weapons->GetReloadState() == EGPReloadState::Idle);
			Held->CheckAmmo(this, TEXT("按住后恢复连射并射空"), 0, 0);
			TestTrue(TEXT("续射打空再次换弹"), Held->Weapons->GetReloadState() == EGPReloadState::Reloading);
			Held->Player->StopWeaponFire();
		}
		if (Step == 35)
		{
			Held->CheckAmmo(this, TEXT("第二次换弹完成"), 2, 0);
			TestTrue(TEXT("松开后不再射击"), Held->Weapons->GetReloadState() == EGPReloadState::Idle);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoAutoBurstTest, "GPlan.Weapon.AmmoAutoBurst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoAutoBurstTest::RunTest(const FString& Parameters)
{
	// 不按 R，确保只有末发自动请求能让 Q 结束后启动换弹。
	const TSharedRef<FGPAmmoTestScene> Scene = MakeShared<FGPAmmoTestScene>();
	const FGameplayAbilitySpecHandle Q = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestLongRadialBurst::StaticClass(), 1));
	if (!TestTrue(TEXT("真实 Q 已激活"), Scene->ASC->TryActivateAbility(Q))) { return false; }
	Scene->Player->StartWeaponFire();
	Scene->CheckAmmo(this, TEXT("Q 中首发"), 1, 0);
	int32 Step = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Step]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		++Step;
		if (Step == 5)
		{
			Scene->CheckAmmo(this, TEXT("Q 中连射打空"), 0, 0);
			TestTrue(TEXT("未按 R 自动等待"), Scene->Weapons->GetReloadState() == EGPReloadState::Waiting);
			Scene->Player->StopWeaponFire();
		}
		if (Step == 13)
		{
			TestFalse(TEXT("Q 自然结束已释放换弹限制"), Scene->ASC->HasMatchingGameplayTag(GPGameplayTags::State_BlockWeaponReload));
			Scene->CheckAmmo(this, TEXT("解禁后未到装填时间"), 0, 0);
			TestTrue(TEXT("松开后自动装填仍开始"), Scene->Weapons->GetReloadState() == EGPReloadState::Reloading);
		}
		if (Step == 22)
		{
			Scene->CheckAmmo(this, TEXT("自动装满且不续射"), 2, 0);
			TestTrue(TEXT("无遗留请求"), Scene->Weapons->GetReloadState() == EGPReloadState::Idle);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoRejectedSkillTest, "GPlan.Weapon.AmmoRejectedSkill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoRejectedSkillTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPAmmoTestScene> Scene = MakeShared<FGPAmmoTestScene>();
	Scene->Player->StartWeaponFire();
	Scene->Player->StopWeaponFire();
	Scene->Weapons->RequestReload();
	int32 Step = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Step]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		++Step;
		if (Step == 4)
		{
			const FGameplayAbilitySpecHandle Q = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestUnconfiguredRadialBurst::StaticClass(), 1));
			const FGameplayAbilitySpecHandle Dash = Scene->ASC->GiveAbility(FGameplayAbilitySpec(UGPTestInvalidDodge::StaticClass(), 1));
			AddExpectedMessagePlain(TEXT("环射弹丸类或伤害配置无效"), ELogVerbosity::Warning);
			TestFalse(TEXT("无效 Q 拒绝激活"), Scene->ASC->TryActivateAbility(Q));
			AddExpectedMessagePlain(TEXT("闪避状态或无敌和冷却配置无效"), ELogVerbosity::Warning);
			TestFalse(TEXT("无效 Dash 拒绝激活"), Scene->ASC->TryActivateAbility(Dash));
			TestTrue(TEXT("原换弹继续"), Scene->Weapons->GetReloadState() == EGPReloadState::Reloading);
		}
		if (Step == 10)
		{
			Scene->CheckAmmo(this, TEXT("失败技能未重置计时"), 2, 0);
			TestTrue(TEXT("原计时已完成"), Scene->Weapons->GetReloadState() == EGPReloadState::Idle);
			return true;
		}
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPAmmoCleanupTest, "GPlan.Weapon.AmmoCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPAmmoCleanupTest::RunTest(const FString& Parameters)
{
	{
		FGPAmmoTestScene Scene;
		Scene.Player->StartWeaponFire();
		Scene.Player->StopWeaponFire();
		Scene.ASC->AddLooseGameplayTag(GPGameplayTags::State_BlockWeaponReload);
		Scene.Weapons->RequestReload();
		const FName Socket = Scene.Weapons->AttachSocketName;
		Scene.Weapons->AttachSocketName = TEXT("MissingSocket");
		AddExpectedMessagePlain(TEXT("未找到武器挂点"), ELogVerbosity::Warning);
		TestFalse(TEXT("等待中切枪失败"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
		TestTrue(TEXT("失败保留等待"), Scene.Weapons->GetReloadState() == EGPReloadState::Waiting);
		Scene.Weapons->AttachSocketName = Socket;
		TestTrue(TEXT("等待中成功切枪"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
		Scene.ASC->RemoveLooseGameplayTag(GPGameplayTags::State_BlockWeaponReload);
		TestTrue(TEXT("旧请求不作用于新枪"), Scene.Weapons->GetReloadState() == EGPReloadState::Idle);
		Scene.CheckAmmo(this, TEXT("新枪保留弹量"), 3, 2);
	}
	for (int32 Case = 0; Case < 3; ++Case)
	{
		FGPAmmoTestScene Scene;
		Scene.Player->StartWeaponFire();
		Scene.Player->StopWeaponFire();
		Scene.Weapons->RequestReload();
		Scene.ASC->AddLooseGameplayTag(GPGameplayTags::State_BlockWeaponReload);
		TestTrue(TEXT("限制中断后等待"), Scene.Weapons->GetReloadState() == EGPReloadState::Waiting);
		if (Case == 0) { Scene.Controller->UnPossess(); }
		else if (Case == 1) { Scene.Player->HandleDeath(nullptr, nullptr); }
		else
		{
			AGPGameMode* Mode = Scene.World->GetAuthGameMode<AGPGameMode>();
			Mode->KillsToWin = 1;
			Mode->NotifyEnemyKilled(Scene.World->SpawnActor<AActor>());
			TestTrue(TEXT("权威结算"), Mode->IsMatchEnded());
		}
		Scene.ASC->RemoveLooseGameplayTag(GPGameplayTags::State_BlockWeaponReload);
		TestTrue(TEXT("清理后不恢复换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Idle);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponGeometryTest, "GPlan.Weapon.HitscanGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponGeometryTest::RunTest(const FString& Parameters)
{
	FGPWeaponTestWorld Scene;
	AGPPlayerCharacter* Player = Scene.World->SpawnActor<AGPPlayerCharacter>(FVector(0, 0, 200), FRotator::ZeroRotator);
	AGPWeaponBase* Weapon = Scene.World->SpawnActor<AGPWeaponBase>();
	if (!TestTrue(TEXT("几何测试射手和枪"), Player && Weapon)) { return false; }
	const FVector Muzzle(80, 0, 200);
	const FVector Camera(-180, 90, 200);
	const FVector Direction = FVector::ForwardVector;
	FGPWeaponTraceResult Result;
	auto Trace = [&](FVector View, FVector Forward, bool bTopDown = false)
	{
		return TestTrue(TEXT("解析合法射击"), GPWeaponTrace::TraceShot(*Player, *Weapon, Muzzle,
			1000.0, View, Forward, bTopDown, false, Result));
	};
	Trace(Camera, Direction);
	TestFalse(TEXT("相机和枪口前方无目标"), Result.Hit.bBlockingHit);
	TestTrue(TEXT("射程从枪口开始"), Result.Start == Muzzle && FMath::IsNearlyEqual(FVector::Distance(Result.End, Muzzle), 1000.0));

	ATriggerBox* Trigger = Scene.World->SpawnActor<ATriggerBox>(FVector(120, 0, 200), FRotator::ZeroRotator);
	Trigger->GetCollisionComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	AGPProjectile* PlayerBullet = Scene.World->SpawnActor<AGPTestPlayerProjectile>(FVector(160, 0, 200), FRotator::ZeroRotator);
	AGPProjectile* EnemyBullet = Scene.World->SpawnActor<AGPProjectile>(FVector(185, 0, 200), FRotator::ZeroRotator);
	CastChecked<UPrimitiveComponent>(EnemyBullet->GetRootComponent())->SetCollisionObjectType(ECC_GameTraceChannel3);
	AGPEnemyCharacter* Far = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(700, 0, 200), FRotator::ZeroRotator);
	AGPEnemyCharacter* Near = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(400, 0, 200), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("真实碰撞对象"), Trigger && PlayerBullet && EnemyBullet && Near && Far)) { return false; }
	Trace(Muzzle, Direction);
	TestTrue(TEXT("越过触发盒和两种在途弹丸后命中最近胶囊"), Result.Hit.GetComponent() == Near->GetCapsuleComponent());
	TestTrue(TEXT("胶囊回退没有骨骼"), Result.Hit.BoneName.IsNone());

	AActor* Wall = Scene.World->SpawnActor<AActor>();
	UBoxComponent* Cover = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Cover);
	Cover->SetBoxExtent(FVector(1, 15, 75));
	Cover->SetCollisionProfileName(TEXT("BlockAll"));
	Cover->RegisterComponent();
	Cover->SetWorldLocation(FVector(100, 0, 200));
	Trace(Camera, (Near->GetActorLocation() - Camera).GetSafeNormal());
	TestTrue(TEXT("越肩准星看得到敌人，枪口仍打在近墙"), Result.Hit.GetActor() == Wall && !Result.bBarrelBlocked);
	Trace(Muzzle, Direction);
	TestTrue(TEXT("第一人称选中墙面"), Result.Hit.GetActor() == Wall);

	Cover->SetWorldLocation(FVector(50, 0, 200));
	Trace(Camera, (Near->GetActorLocation() - Camera).GetSafeNormal());
	TestTrue(TEXT("枪口已越过薄墙，枪管短段挡住整发"), Result.bBarrelBlocked && Result.Hit.GetActor() == Wall);
	Cover->SetWorldLocation(Muzzle);
	Trace(Camera, Direction);
	TestTrue(TEXT("枪口嵌入墙体被拦截"), Result.bBarrelBlocked && Result.Hit.GetActor() == Wall);
	Cover->SetWorldLocation(FVector(0, 0, 200));
	Trace(Camera, Direction);
	TestTrue(TEXT("枪管起点嵌入墙体被拦截"), Result.bBarrelBlocked && Result.Hit.GetActor() == Wall);

	Cover->SetWorldLocation(FVector(50, 200, 200));
	Trace(FVector(35, 0, 600), -FVector::UpVector, true);
	TestTrue(TEXT("俯视准星夹在枪口与身体之间仍向外射"), Result.Hit.GetActor() == Near);
	TestEqual(TEXT("俯视射线严格水平"), Result.End.Z, Muzzle.Z);
	Trace(FVector(0, 0, 600), -FVector::UpVector, true);
	TestTrue(TEXT("俯视准星与角色重合时沿角色前向"), Result.Hit.GetActor() == Near);
	TestFalse(TEXT("拒绝无法与俯视平面相交的鼠标射线"), GPWeaponTrace::TraceShot(*Player, *Weapon,
		Muzzle, 1000.0, Camera, Direction, true, false, Result));
	// 固定随机流让散布边界可重复；圆锥角由与中心方向的点积反算，俯视则检查每条射线的 Z 分量。
	FRandomStream SpreadRandom(7319);
	for (int32 Index = 0; Index < 128; ++Index)
	{
		const FVector Spread = GPWeaponTrace::MakeSpreadDirection(Direction, FMath::DegreesToRadians(7.0f), false, SpreadRandom);
		TestTrue(TEXT("圆锥弹片未超过配置半角"), FMath::Acos(FMath::Clamp(FVector::DotProduct(Direction, Spread), -1.0, 1.0))
			<= FMath::DegreesToRadians(7.0f) + 1.e-5);
	}
	FRandomStream TopDownRandom(991);
	for (int32 Index = 0; Index < 32; ++Index)
	{
		const FVector Spread = GPWeaponTrace::MakeSpreadDirection(Direction, FMath::DegreesToRadians(12.0f), true, TopDownRandom);
		TestTrue(TEXT("俯视弹片只偏航且长度为一"), FMath::IsNearlyZero(Spread.Z) && FMath::IsNearlyEqual(Spread.Size(), 1.0f));
	}
	FRandomStream ZeroRandom(3);
	TestTrue(TEXT("零角度不改变中心射向"), GPWeaponTrace::MakeSpreadDirection(Direction, 0.0f, false, ZeroRandom).Equals(Direction));
	// 枪口射线逐颗独立查场景：中心线被窄墙挡住时，偏开的弹片仍可绕过该墙命中后方空间。
	Cover->SetWorldLocation(FVector(180, 0, 200));
	FGPWeaponShotContext ShotContext;
	TestTrue(TEXT("准备一发共享枪管短段"), GPWeaponTrace::PrepareShot(*Player, *Weapon, Muzzle, 1000.0,
		Muzzle, Direction, false, ShotContext));
	FGPWeaponTraceResult CenterPellet, SidePellet;
	GPWeaponTrace::TracePellet(*Player, *Weapon, ShotContext, Direction, 1000.0, CenterPellet);
	GPWeaponTrace::TracePellet(*Player, *Weapon, ShotContext,
		Direction.RotateAngleAxis(10.0f, FVector::UpVector), 1000.0, SidePellet);
	TestTrue(TEXT("中心弹片被薄墙挡住"), CenterPellet.Hit.GetActor() == Wall);
	TestFalse(TEXT("偏转弹片独立通过墙边"), SidePellet.Hit.GetActor() == Wall);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponAssetBodiesTest, "GPlan.Weapon.HitscanAssetBodies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponAssetBodiesTest::RunTest(const FString& Parameters)
{
	FGPWeaponTestWorld Scene;
	for (const TCHAR* Name : {TEXT("BP_RangedEnemy"), TEXT("BP_EnemyDummy")})
	{
		// 公开工作树没有美术资产。完整工程从真实蓝图实例验证查询，资产只读。
		const FString Package = FString::Printf(TEXT("/Game/GPlan/Characters/%s"), Name);
		if (!FPackageName::DoesPackageExist(Package))
		{
			AddInfo(FString::Printf(TEXT("当前工作树无 %s，跳过资产探测"), Name));
			continue;
		}
		UClass* Class = LoadClass<ACharacter>(nullptr, *(Package + TEXT(".") + Name + TEXT("_C")));
		if (!TestNotNull(Name, Class)) { return false; }
		ACharacter* Target = Scene.World->SpawnActor<ACharacter>(Class, FVector(500, 0, 250), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("完整资产生成实例"), Target)) { return false; }
		USkeletalMeshComponent* Mesh = Target->GetMesh();
		TestEqual(TEXT("Mesh 仅查询"), Mesh->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);
		TestEqual(TEXT("胶囊不抢骨骼"), Target->GetCapsuleComponent()->GetCollisionResponseToChannel(GPWeaponTrace::HitChannel), ECR_Ignore);
		for (ECollisionChannel Channel : {ECC_Pawn, ECC_Visibility, ECC_Camera, ECC_GameTraceChannel2, ECC_GameTraceChannel3})
		{
			TestEqual(TEXT("Mesh 保持原有移动、视线与弹丸通道无阻挡"), Mesh->GetCollisionResponseToChannel(Channel), ECR_Ignore);
		}
		for (FName Bone : {GPWeaponTrace::HeadBone, FName(TEXT("pelvis"))})
		{
			const FBodyInstance* Body = Mesh->GetBodyInstance(Bone, false);
			if (!TestTrue(Bone.ToString(), Body && Body->IsValidBodyInstance())) { return false; }
			const FVector Center = Body->GetBodyBounds().GetCenter();
			FHitResult Hit;
			Scene.World->LineTraceSingleByChannel(Hit, Center - FVector(150, 0, 0),
				Center + FVector(150, 0, 0), GPWeaponTrace::HitChannel);
			TestTrue(FString(Name) + TEXT(" 实际 Mesh 查询命中"), Hit.GetComponent() == Mesh);
			TestEqual(FString(Name) + TEXT(" 实际物理体骨名"), Hit.BoneName, Bone);
		}
		Target->Destroy();
	}
	return true;
}

namespace
{
	void AimTestCamera(ACameraActor& Camera, APlayerController& Controller, const FVector& Origin, const FVector& Point)
	{
		Camera.SetActorLocationAndRotation(Origin, (Point - Origin).Rotation());
		Controller.SetViewTarget(&Camera);
		Controller.PlayerCameraManager->UpdateCamera(0.0f);
	}

	void FireTestShot(AGPPlayerCharacter& Player)
	{
		Player.StartWeaponFire();
		Player.StopWeaponFire();
	}

	int32 CountProjectiles(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<AGPProjectile> It(World); It; ++It) { ++Count; }
		return Count;
	}

	AGPEnemyDummy* SpawnHitscanDummy(UWorld* World)
	{
		const FTransform Transform(FVector(600, 0, 200));
		AGPEnemyDummy* Target = World->SpawnActorDeferred<AGPEnemyDummy>(AGPEnemyDummy::StaticClass(), Transform);
		if (!Target) { return nullptr; }
		USkeletalMesh* Mesh = NewObject<USkeletalMesh>(Target);
		{
			// 修改器析构时重建引用骨架，注册组件前必须结束编辑。
			FReferenceSkeletonModifier Bones(Mesh->GetRefSkeleton(), nullptr);
			Bones.Add(FMeshBoneInfo(TEXT("pelvis"), TEXT("pelvis"), INDEX_NONE), FTransform::Identity);
			Bones.Add(FMeshBoneInfo(TEXT("head"), TEXT("head"), 0), FTransform::Identity);
		}

		UPhysicsAsset* Asset = NewObject<UPhysicsAsset>(Mesh);
		for (FName Bone : {FName(TEXT("pelvis")), GPWeaponTrace::HeadBone})
		{
			USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Asset);
			Body->BoneName = Bone;
			FKSphereElem& Shape = Body->AggGeom.SphereElems.Emplace_GetRef(16.0f);
			Shape.Center.Z = Bone == GPWeaponTrace::HeadBone ? 145.0 : 75.0;
			Asset->SkeletalBodySetups.Add(Body);
		}
		Asset->UpdateBodySetupIndexMap();
		Asset->UpdateBoundsBodiesArray();
		Mesh->SetPhysicsAsset(Asset);
		Target->GetMesh()->SetSkeletalMesh(Mesh);
		Target->FinishSpawning(Transform);
		return Target;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanModesTest, "GPlan.Weapon.HitscanModes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanModesTest::RunTest(const FString& Parameters)
{
	for (bool bHitscan : {false, true})
	{
		for (bool bAmmo : {false, true})
		{
			FGPAmmoTestScene Scene(false, bHitscan, bAmmo);
			if (!bHitscan && bAmmo)
			{
				TestTrue(TEXT("实体弹匣模式装备步枪"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
			}
			AGPTestAmmoRifle* Weapon = Cast<AGPTestAmmoRifle>(Scene.Weapons->GetCurrentWeapon());
			if (!TestNotNull(TEXT("普通武器"), Weapon)) { return false; }
			// 即时命中一组无 ProjectileClass，另一组保留配置以检查不会同时生成。
			Weapon->SetProjectileForTest(!bHitscan || !bAmmo);
			AGPEnemyCharacter* Enemy = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(550, 0, 200), FRotator::ZeroRotator);
			ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
			if (!TestTrue(TEXT("真实射击对象"), Enemy && Camera)) { return false; }
			FVector Muzzle;
			if (bHitscan && !TestTrue(TEXT("即时命中测试使用可读取的 Muzzle"), Weapon->TryGetMuzzleLocation(Muzzle)))
			{
				return false;
			}
			AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), Enemy->GetActorLocation());
			FireTestShot(*Scene.Player);
			TestEqual(TEXT("按开关选择唯一射击路径"), CountProjectiles(Scene.World), bHitscan ? 0 : 1);
			TestEqual(TEXT("只有即时命中同步扣血"), Enemy->GetHP(), bHitscan ? 75.0f : 100.0f);
			if (bAmmo)
			{
				Scene.CheckAmmo(this, TEXT("按次扣弹"), 2, 2);
				// 用真实开火入口验证打空同样消耗，避免与已有弹丸或碰撞体重叠。
				AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), FVector(600, 650, 400));
				FireTestShot(*Scene.Player);
				Scene.CheckAmmo(this, TEXT("第二发扣弹"), 1, 2);
				TestEqual(TEXT("未命中不追加伤害"), Enemy->GetHP(), bHitscan ? 75.0f : 100.0f);
			}
			else
			{
				TestFalse(TEXT("关闭弹药时不会进入换弹"), Scene.Weapons->RequestReload());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanCloseTest, "GPlan.Weapon.HitscanClose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanCloseTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	AGPWeaponBase* Rifle = Scene.Weapons->GetCurrentWeapon();
	AGPEnemyDummy* Target = SpawnHitscanDummy(Scene.World);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("贴身测试武器、骨骼靶和相机"), Rifle && Target && Camera)) { return false; }
	Target->SetActorLocation(FVector(120, 0, 200));
	const FBodyInstance* Body = Target->GetMesh()->GetBodyInstance(TEXT("pelvis"), false);
	const FBodyInstance* Head = Target->GetMesh()->GetBodyInstance(GPWeaponTrace::HeadBone, false);
	if (!TestTrue(TEXT("贴身靶身体和头部可查询"), Body && Head && Body->IsValidBodyInstance()
		&& Head->IsValidBodyInstance())) { return false; }

	// 保持枪口在碰撞体内部，从正常开火入口验证实际扣血与扣弹。
	auto PlaceMuzzle = [&](const FVector& Center)
	{
		FVector Muzzle;
		if (!Rifle->TryGetMuzzleLocation(Muzzle)) { return false; }
		Rifle->AddActorWorldOffset(Center - Muzzle);
		AimTestCamera(*Camera, *Scene.Controller, FVector(-180, 90, 200), Center);
		return Rifle->TryGetMuzzleLocation(Muzzle) && Muzzle.Equals(Center, 0.1);
	};
	if (!TestTrue(TEXT("枪口伸入躯干"), PlaceMuzzle(Body->GetBodyBounds().GetCenter()))) { return false; }
	AActor* Wall = Scene.World->SpawnActor<AActor>();
	UBoxComponent* Cover = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Cover);
	Cover->SetBoxExtent(FVector(1, 15, 100));
	Cover->SetCollisionProfileName(TEXT("BlockAll"));
	Cover->RegisterComponent();
	Cover->SetWorldLocation(FVector(50, 0, 200));
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("枪口伸过薄墙进入靶内仍被墙挡住"), Target->GetHP(), 100.0f);
	Scene.CheckAmmo(this, TEXT("薄墙挡弹仍扣一发"), 2, 2);

	Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("移除薄墙后贴身躯干只扣一次 25"), Target->GetHP(), 75.0f);
	Scene.CheckAmmo(this, TEXT("贴身命中扣一发"), 1, 2);
	if (!TestTrue(TEXT("枪口伸入头部"), PlaceMuzzle(Head->GetBodyBounds().GetCenter()))) { return false; }
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("贴身爆头按头部倍率扣 50"), Target->GetHP(), 25.0f);
	Scene.CheckAmmo(this, TEXT("贴身爆头扣一发"), 0, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanPelletsTest, "GPlan.Weapon.HitscanPellets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanPelletsTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	AGPEnemyCharacter* Enemy = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(550, 0, 200), FRotator::ZeroRotator);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("多弹片测试对象已生成"), Rifle && Enemy && Camera)) { return false; }
	Rifle->SetBaseDamageForTest(8.0f);
	Rifle->SetPelletsForTest(4, 0.0f);
	AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), Enemy->GetActorLocation());
	UGPTestHPChangeListener* Listener = NewObject<UGPTestHPChangeListener>(Scene.World);
	Enemy->OnHPChanged.AddUniqueDynamic(Listener, &UGPTestHPChangeListener::OnChanged);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("四颗命中按每颗 8 点累计为 32"), Enemy->GetHP(), 68.0f);
	TestEqual(TEXT("同一目标的一发只广播一次 HP 变化，证明只投递一份 GE"), Listener->Count, 1);
	Scene.CheckAmmo(this, TEXT("四颗弹片只消耗一发"), 2, 2);
	TestEqual(TEXT("一发多弹片不生成实体枪弹"), CountProjectiles(Scene.World), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponPelletTargetsTest, "GPlan.Weapon.HitscanPelletTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponPelletTargetsTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	Scene.Controller->ClientSetHUD(AGPCombatHUD::StaticClass());
	AGPCombatHUD* HUD = Scene.Controller->GetHUD<AGPCombatHUD>();
	if (!TestNotNull(TEXT("通过控制器安装战斗 HUD"), HUD)) { return false; }
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	AGPEnemyDummy* Left = SpawnHitscanDummy(Scene.World);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("混合命中测试场景"), Rifle && Left && Camera)) { return false; }
	const FBodyInstance* Body = Left->GetMesh()->GetBodyInstance(TEXT("pelvis"), false);
	FVector Muzzle;
	if (!TestTrue(TEXT("枪口和躯干物理体有效"), Rifle->TryGetMuzzleLocation(Muzzle)
		&& Body && Body->IsValidBodyInstance())) { return false; }

	// 固定散布序列，不替换命中结果。以枪口为原点，沿 X 正向瞄准，三条射线到达 500 cm 处时
	// (Y,Z) 约为 (-67,-63)、(-58,15)、(78,2)。左靶两个半径 16 cm 的球心上下相距 70 cm。
	Rifle->SetPelletsForTest(3, 15.0f);
	Rifle->SetBaseDamageForTest(8.0f);
	Rifle->SetSpreadSeedForTest(27923);
	Left->AddActorWorldOffset(Muzzle + FVector(500, -63, -59) - Body->GetBodyBounds().GetCenter());
	AGPEnemyCharacter* Right = Scene.World->SpawnActor<AGPEnemyCharacter>(Muzzle + FVector(500, 78, 0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("右侧胶囊靶"), Right)) { return false; }
	AimTestCamera(*Camera, *Scene.Controller, Muzzle, Muzzle + FVector(1000, 0, 0));
	UGPTestHPChangeListener* LeftEvents = NewObject<UGPTestHPChangeListener>(Scene.World);
	UGPTestHPChangeListener* RightEvents = NewObject<UGPTestHPChangeListener>(Scene.World);
	Left->OnHPChanged.AddUniqueDynamic(LeftEvents, &UGPTestHPChangeListener::OnChanged);
	Right->OnHPChanged.AddUniqueDynamic(RightEvents, &UGPTestHPChangeListener::OnChanged);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("左靶一颗身体 8 加一颗头部 16"), Left->GetHP(), 76.0f);
	TestEqual(TEXT("右靶独立受到一颗身体伤害"), Right->GetHP(), 92.0f);
	TestEqual(TEXT("左靶只结算一次"), LeftEvents->Count, 1);
	TestEqual(TEXT("右靶只结算一次"), RightEvents->Count, 1);
	Scene.CheckAmmo(this, TEXT("一枪命中两敌只扣一发"), 2, 2);
	TestEqual(TEXT("三个不同部位留下三个可见落点"), HUD->ImpactFlashes.Num(), 3);
	TestEqual(TEXT("两身一头只留下一个金色 X"), HUD->HitMarkerType, EGPShotImpactType::EnemyHead);
	const double HeadMarkerEnd = HUD->HitMarkerEndsAt;
	TestTrue(TEXT("一发的 X 到期于当前时钟加 0.16 秒"), FMath::IsNearlyEqual(
		HeadMarkerEnd - Scene.World->GetTimeSeconds(), 0.16, 0.001));

	// 把枪口移入左靶躯干，再在枪管中间放一堵薄墙。第二枪全挡，第三枪撤墙后全部贴身命中。
	Scene.World->Tick(LEVELTICK_TimeOnly, 0.125f);
	const FVector CloseBody = Scene.Player->GetActorLocation() + FVector(120, 0, 0);
	Left->AddActorWorldOffset(CloseBody - Body->GetBodyBounds().GetCenter());
	Rifle->AddActorWorldOffset(CloseBody - Muzzle);
	AActor* Wall = Scene.World->SpawnActor<AActor>();
	UBoxComponent* Cover = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Cover);
	Cover->SetBoxExtent(FVector(1, 15, 75));
	Cover->SetCollisionProfileName(TEXT("BlockAll"));
	Cover->RegisterComponent();
	Cover->SetWorldLocation(CloseBody - FVector(70, 0, 0));
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("薄墙挡住所有弹片"), Left->GetHP(), 76.0f);
	Scene.CheckAmmo(this, TEXT("全挡仍只消耗一发"), 1, 2);
	if (TestEqual(TEXT("旧火花到期，薄墙共享短段只留一个落点"), HUD->ImpactFlashes.Num(), 1))
	{
		const FGPShotImpact& Impact = HUD->ImpactFlashes[0].Impact;
		TestEqual(TEXT("枪管挡点归类为墙面"), Impact.Type, EGPShotImpactType::Surface);
		TestTrue(TEXT("真实挡点在薄墙正面，法线朝向射手"), Impact.Point.Equals(CloseBody - FVector(71, 0, 0), 0.2)
			&& Impact.Normal.Equals(-FVector::ForwardVector, 0.01));
	}
	TestEqual(TEXT("打墙没有刷新上一次 X"), HUD->HitMarkerEndsAt, HeadMarkerEnd);
	Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("贴身三颗身体弹片合计再扣 24"), Left->GetHP(), 52.0f);
	TestEqual(TEXT("贴身只增加一次 HP 回调"), LeftEvents->Count, 2);
	TestEqual(TEXT("后方靶没有受到额外伤害"), RightEvents->Count, 1);
	Scene.CheckAmmo(this, TEXT("末发消耗完毕"), 0, 2);
	TestTrue(TEXT("末发自动换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Reloading);
	if (TestEqual(TEXT("三颗贴身弹片只增加一个可见落点"), HUD->ImpactFlashes.Num(), 2))
	{
		const FGPShotImpact& Impact = HUD->ImpactFlashes.Last().Impact;
		TestEqual(TEXT("贴身命中躯干归类为身体"), Impact.Type, EGPShotImpactType::EnemyBody);
		TestTrue(TEXT("短段命中在半径 16 cm 的躯干表面"), FMath::IsNearlyEqual(
			FVector::Distance(Impact.Point, CloseBody), 16.0, 0.2));
	}
	TestEqual(TEXT("后一发身体标记为白色"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	TestTrue(TEXT("末发已刷新 X"), HUD->HitMarkerEndsAt > HeadMarkerEnd);
	Scene.World->Tick(LEVELTICK_TimeOnly, 0.25f);
	HUD->PruneImpacts(Scene.World->GetTimeSeconds());
	TestEqual(TEXT("0.25 秒后只有墙点仍可见"), HUD->ImpactFlashes.Num(), 1);
	Scene.World->Tick(LEVELTICK_TimeOnly, 0.25f);
	HUD->PruneImpacts(Scene.World->GetTimeSeconds());
	TestTrue(TEXT("超过 0.45 秒的墙点到期"), HUD->ImpactFlashes.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanDamageTest, "GPlan.Weapon.HitscanDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanDamageTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FGPAmmoTestScene> Scene = MakeShared<FGPAmmoTestScene>(false, true);
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene->Weapons->GetCurrentWeapon());
	AGPEnemyDummy* Target = SpawnHitscanDummy(Scene->World);
	ACameraActor* Camera = Scene->World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("射手装备、骨骼靶和相机"), Rifle && Target && Camera)) { return false; }
	const FBodyInstance* Body = Target->GetMesh()->GetBodyInstance(TEXT("pelvis"), false);
	const FBodyInstance* Head = Target->GetMesh()->GetBodyInstance(GPWeaponTrace::HeadBone, false);
	if (!TestTrue(TEXT("身体和头部均创建真实查询物理体"), Body && Head && Body->IsValidBodyInstance()
		&& Head->IsValidBodyInstance())) { return false; }
	const FVector View(0, 50, 180);
	AimTestCamera(*Camera, *Scene->Controller, View, Body->GetBodyBounds().GetCenter());

	Rifle->SetProjectileForTest(true);
	Rifle->SetHitscanEffectForTest(false);
	FireTestShot(*Scene->Player);
	Rifle->SetHitscanEffectForTest(true);
	Rifle->SetMuzzleForTest(false);
	FireTestShot(*Scene->Player);
	Rifle->SetMuzzleForTest(true);
	Scene->CheckAmmo(this, TEXT("缺 GE 或枪口均未扣弹"), 3, 2);
	TestEqual(TEXT("无效配置无伤害"), Target->GetHP(), 100.0f);
	TestEqual(TEXT("无效配置不回退到弹丸"), CountProjectiles(Scene->World), 0);

	UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();
	TargetASC->AddLooseGameplayTag(GPGameplayTags::State_Invulnerable);
	FireTestShot(*Scene->Player);
	TargetASC->RemoveLooseGameplayTag(GPGameplayTags::State_Invulnerable);
	TestEqual(TEXT("命中无敌靶时 GAS 不扣血"), Target->GetHP(), 100.0f);
	Scene->CheckAmmo(this, TEXT("命中无敌仍扣弹"), 2, 2);
	FireTestShot(*Scene->Player);
	TestEqual(TEXT("真实身体命中造成 25"), Target->GetHP(), 75.0f);
	Scene->CheckAmmo(this, TEXT("身体命中扣一发"), 1, 2);

	AimTestCamera(*Camera, *Scene->Controller, View, Head->GetBodyBounds().GetCenter());
	FireTestShot(*Scene->Player);
	TestEqual(TEXT("真实头部命中造成 50"), Target->GetHP(), 25.0f);
	Scene->CheckAmmo(this, TEXT("末发先入空匣"), 0, 2);
	TestTrue(TEXT("末发自动换弹"), Scene->Weapons->GetReloadState() == EGPReloadState::Reloading);
	TestFalse(TEXT("末发停连射计时"), Scene->World->GetTimerManager().IsTimerActive(Rifle->GetFireTimerForTest()));
	FireTestShot(*Scene->Player);
	TestEqual(TEXT("空匣期间无伤害"), Target->GetHP(), 25.0f);
	TestEqual(TEXT("所有即时命中均无实体枪弹"), CountProjectiles(Scene->World), 0);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Scene, Frames = 0]() mutable
	{
		if (!Scene->TickFrame()) { return false; }
		if (++Frames < 12) { return false; }
		Scene->CheckAmmo(this, TEXT("换弹完成实际转移两发"), 2, 0);
		TestTrue(TEXT("换弹已结束"), Scene->Weapons->GetReloadState() == EGPReloadState::Idle);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWeaponHitscanSwitchTest, "GPlan.Weapon.HitscanSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPWeaponHitscanSwitchTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	AGPEnemyCharacter* Enemy = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(550, 0, 200), FRotator::ZeroRotator);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("射击场景"), Enemy && Camera && Scene.Weapons->GetCurrentWeapon())) { return false; }
	AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), Enemy->GetActorLocation());

	UGPTestWeaponListener* Listener = NewObject<UGPTestWeaponListener>(Scene.Player);
	Listener->Component = Scene.Weapons;
	Listener->bEquipPistolOnAmmoChanged = true;
	Scene.Weapons->OnAmmoChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
	auto* Original = CastChecked<AGPTestAmmoRifle>(Scene.Weapons->GetCurrentWeapon());
	Scene.Player->StartWeaponFire();
	TestEqual(TEXT("扣弹事件同步切为手枪"), Scene.Weapons->GetCurrentWeapon()->GetWeaponType(), EGPWeaponType::Pistol);
	TestFalse(TEXT("首发回调切枪后旧枪不重启 Timer"), Scene.World->GetTimerManager().IsTimerActive(Original->GetFireTimerForTest()));
	TestEqual(TEXT("已确认的旧枪射击仍结算一次"), Enemy->GetHP(), 75.0f);
	Scene.Player->StopWeaponFire();
	Scene.CheckAmmo(this, TEXT("新枪不代付旧枪弹量"), 2, 0);
	TestTrue(TEXT("切回原枪"), Scene.Weapons->TryEquipWeapon(EGPWeaponType::Rifle));
	Scene.CheckAmmo(this, TEXT("原枪扣一发"), 2, 2);

	const FGameplayAbilitySpecHandle Burst = Scene.ASC->GiveAbility(FGameplayAbilitySpec(UGPTestRadialBurst::StaticClass(), 1));
	TestTrue(TEXT("持即时命中武器时仍可激活环射"), Scene.ASC->TryActivateAbility(Burst));
	TestEqual(TEXT("环射继续生成配置的四颗实体弹丸"), CountProjectiles(Scene.World), 4);
	Scene.CheckAmmo(this, TEXT("环射不消耗枪弹"), 2, 2);
	return true;
}

namespace
{
	/** 只为真实鼠标反投影提供屏幕尺寸和像素位置。NullRHI 视口无需分配渲染资源。 */
	class FGPRecoilTestViewport : public FDummyViewport
	{
	public:
		explicit FGPRecoilTestViewport(UGameViewportClient* Client) : FDummyViewport(Client)
		{
			SizeX = 800;
			SizeY = 600;
		}

		virtual void GetMousePos(FIntPoint& Position, bool bLocalPosition) override
		{
			Position = FIntPoint(400, 300);
		}
	};

	/** 无界面场景没有常规 LocalPlayer 的输入循环，推进真实世界时钟后调用同一个旋转入口。 */
	void AdvanceRecoilView(FGPAmmoTestScene& Scene, float Seconds)
	{
		Scene.World->Tick(LEVELTICK_TimeOnly, Seconds);
		Scene.Controller->UpdateRotation(Scene.World->GetDeltaSeconds());
	}

	double RecoilViewPitch(const FGPAmmoTestScene& Scene)
	{
		return FRotator::NormalizeAxis(Scene.Controller->GetControlRotation().Pitch);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRecoilHitscanTest, "GPlan.Weapon.Recoil.Hitscan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRecoilHitscanTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	AGPEnemyCharacter* Enemy = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(550, 0, 200), FRotator::ZeroRotator);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("真实即时命中场景"), Rifle && Enemy && Camera && Scene.Controller->PlayerCameraManager)) { return false; }
	FGPWeaponRecoilSettings& Settings = Rifle->GetRecoilForTest();
	Settings.PitchPerShot = 12;
	Settings.YawByShot.EditorCurveData.AddKey(1, 4);
	Settings.KickDuration = 0.125f;
	Settings.RecoveryDelay = 0.25f;
	Settings.RecoveryDegreesPerSecond = 32;
	const FVector View(0, 70, 220);
	AimTestCamera(*Camera, *Scene.Controller, View, Enemy->GetActorLocation());

	Rifle->SetHitscanEffectForTest(false);
	FireTestShot(*Scene.Player);
	AdvanceRecoilView(Scene, 0.125f);
	TestTrue(TEXT("缺少 GE，整发失败且控制角未动"), Scene.Controller->GetControlRotation().IsNearlyZero());
	Scene.CheckAmmo(this, TEXT("失败未扣弹"), 3, 2);
	Rifle->SetHitscanEffectForTest(true);

	// 首发命中当前视点的目标；同时把控制器置于俯仰限制前 1°、偏航跨 ±180° 前 1°。
	Scene.Controller->PlayerCameraManager->ViewPitchMax = 30;
	Scene.Controller->SetControlRotation(FRotator(29, 179, 0));
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("首发仍从射击前的视点查询并同步扣血"), Enemy->GetHP(), 75.0f);
	TestEqual(TEXT("提交反馈不会同步转动瞄准"), RecoilViewPitch(Scene), 29.0);
	Scene.CheckAmmo(this, TEXT("首发只扣一发"), 2, 2);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("12° 上抬实际只动到俯仰边界"), RecoilViewPitch(Scene), 30.0);
	TestEqual(TEXT("正偏航跨 ±180° 后仍向右 4°"),
		FRotator::NormalizeAxis(Scene.Controller->GetControlRotation().Yaw), -177.0);
	for (int32 Frame = 0; Frame < 4; ++Frame) { AdvanceRecoilView(Scene, 0.125f); }
	TestEqual(TEXT("只从极限回正实际上抬的 1°，停止后不再转"), RecoilViewPitch(Scene), 29.0);
	TestEqual(TEXT("跨界偏航沿最短方向收回 4°"), FRotator::NormalizeAxis(Scene.Controller->GetControlRotation().Yaw), 179.0);

	Rifle->SetPelletsForTest(4, 0);
	Scene.Controller->SetControlRotation(FRotator::ZeroRotator);
	AimTestCamera(*Camera, *Scene.Controller, View, FVector(500, 700, 300));
	FireTestShot(*Scene.Player);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("四颗全部打空也只上抬一发的 12°"), RecoilViewPitch(Scene), 12.0);
	TestEqual(TEXT("打空没有额外伤害"), Enemy->GetHP(), 75.0f);
	Scene.CheckAmmo(this, TEXT("四弹片仍只扣一发"), 1, 2);
	for (int32 Frame = 0; Frame < 5; ++Frame) { AdvanceRecoilView(Scene, 0.125f); }

	AActor* Wall = Scene.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(10, 100, 100));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(200, 0, 200));
	AimTestCamera(*Camera, *Scene.Controller, View, Enemy->GetActorLocation());
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("墙后目标未中弹"), Enemy->GetHP(), 75.0f);
	TestTrue(TEXT("打墙的末发开始自动换弹"), Scene.Weapons->GetReloadState() == EGPReloadState::Reloading);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("自动换弹保留末发的一次反馈"), RecoilViewPitch(Scene), 12.0);
	FireTestShot(*Scene.Player);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("空匣再次按下无新增后坐力"), RecoilViewPitch(Scene), 12.0);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("换弹仍平滑回正，每 0.125 秒收回 4°"), RecoilViewPitch(Scene), 8.0);

	// 调用 Input_Look 使用的引擎轴入口，保留项目灵敏度。压回 5° 后余额只剩 3°，
	// 即使本帧可回正 4° 也应停在零位。测试手动更新，需自行清空本帧的轴累计量。
	Scene.Controller->AddPitchInput(1.0f);
	const float InputScale = static_cast<float>(Scene.Controller->RotationInput.Pitch);
	Scene.Controller->RotationInput = FRotator::ZeroRotator;
	if (!TestTrue(TEXT("该控制器支持俯仰轴输入"), !FMath::IsNearlyZero(InputScale))) { return false; }
	Scene.Controller->AddPitchInput(-5.0f / InputScale);
	AdvanceRecoilView(Scene, 0.125f);
	Scene.Controller->RotationInput = FRotator::ZeroRotator;
	TestTrue(TEXT("实际输入下压后只回收余额，不越过零"), FMath::IsNearlyZero(RecoilViewPitch(Scene), 0.001));
	AdvanceRecoilView(Scene, 0.125f);
	TestTrue(TEXT("压枪与回正结束后控制角保持不动"), FMath::IsNearlyZero(RecoilViewPitch(Scene), 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRecoilLifecycleTest, "GPlan.Weapon.Recoil.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRecoilLifecycleTest::RunTest(const FString& Parameters)
{
	for (int32 Scenario = 0; Scenario < 4; ++Scenario)
	{
		FGPAmmoTestScene Scene(false, true);
		Scene.Controller->ClientSetHUD(AGPCombatHUD::StaticClass());
		AGPCombatHUD* HUD = Scene.Controller->GetHUD<AGPCombatHUD>();
		auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
		ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
		AGPEnemyCharacter* Contact = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(600, 0, 220), FRotator::ZeroRotator);
		if (!TestTrue(TEXT("生命周期场景"), Rifle && Camera && HUD && Contact)) { return false; }
		AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), FVector(600, 0, 220));
		Rifle->GetRecoilForTest().PitchPerShot = 12;
		TestTrue(TEXT("本地持枪 Pawn 满足准星显示条件"), Scene.Controller->GetCombatHUDCharacter() == Scene.Player);

		// 切枪由真实扣弹委托同步触发，应清掉刚提交的反馈，旧枪也不能继续开火。
		if (Scenario == 0)
		{
			UGPTestWeaponListener* Listener = NewObject<UGPTestWeaponListener>(Scene.Player);
			Listener->Component = Scene.Weapons;
			Listener->bEquipPistolOnAmmoChanged = true;
			Scene.Weapons->OnAmmoChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
			FireTestShot(*Scene.Player);
			TestEqual(TEXT("扣弹委托已同步切枪"), Scene.Weapons->GetCurrentWeapon()->GetWeaponType(), EGPWeaponType::Pistol);
			TestEqual(TEXT("命中后同步切枪，旧枪提示已被清理"), Contact->GetHP(), 75.0f);
			TestTrue(TEXT("切枪清理标记和落点"), HUD->HitMarkerEndsAt == 0 && HUD->ImpactFlashes.IsEmpty());
			TestTrue(TEXT("切枪后准星继续显示"), Scene.Controller->GetCombatHUDCharacter() == Scene.Player);
			AdvanceRecoilView(Scene, 0.125f);
			TestTrue(TEXT("旧枪待施加量被清掉"), Scene.Controller->GetControlRotation().IsNearlyZero());
			continue;
		}

		// 先形成可回收余额，再排入一发尚未上抬的反馈。退出后两种角度都不能再改变镜头。
		FireTestShot(*Scene.Player);
		TestTrue(TEXT("一次真实命中产生 X 和火花"), HUD->HitMarkerEndsAt > Scene.World->GetTimeSeconds()
			&& HUD->ImpactFlashes.Num() == 1);
		AdvanceRecoilView(Scene, 0.125f);
		TestEqual(TEXT("清理前实际形成 12° 余额"), RecoilViewPitch(Scene), 12.0);
		FireTestShot(*Scene.Player);
		Scene.CheckAmmo(this, TEXT("清理前第二发确实成功"), 1, 2);
		switch (Scenario)
		{
		case 1:
		{
			Scene.Controller->UnPossess();
			TestNull(TEXT("失去 Pawn 时隐藏准星"), Scene.Controller->GetCombatHUDCharacter());
			AGPPlayerCharacter* NextPawn = Scene.World->SpawnActor<AGPPlayerCharacter>(FVector(0, 500, 200), FRotator::ZeroRotator);
			if (!TestNotNull(TEXT("新 Pawn"), NextPawn)) { return false; }
			Scene.Controller->Possess(NextPawn);
			TestEqual(TEXT("已接管新 Pawn"), Scene.Controller->GetPawn(), static_cast<APawn*>(NextPawn));
			FireTestShot(*Scene.Player);
			Scene.CheckAmmo(this, TEXT("旧 Pawn 不再开火"), 1, 2);
			break;
		}
		case 2:
		{
			// 直接写 HP 只会刷新血量。经敌方 ASC 投递致死 Data.Damage，才会经过正式死亡回调。
			AGPEnemyCharacter* Attacker = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(800, 0, 200), FRotator::ZeroRotator);
			UAbilitySystemComponent* Source = Attacker ? Attacker->GetAbilitySystemComponent() : nullptr;
			if (!TestNotNull(TEXT("致死伤害的来源 ASC"), Source)) { return false; }
			const FGameplayEffectSpecHandle Death = GPDamage::MakeSpec(*Source, Attacker, *Attacker,
				UGPTestHitscanDamage::StaticClass(), Scene.Player->GetHP());
			if (!TestTrue(TEXT("创建有效的真实致死伤害 Spec"), Death.IsValid())) { return false; }
			Source->ApplyGameplayEffectSpecToTarget(*Death.Data, Scene.ASC);
			TestTrue(TEXT("玩家经真实 GAS 伤害回调死亡"), Scene.Player->IsDead());
			break;
		}
		case 3:
		{
			// 常规 LocalPlayer 接入时 UE 为控制器初始化 CurrentMouseCursor。无界面也走同一个入口。
			Scene.Controller->SetPlayer(NewObject<ULocalPlayer>(GEngine));
			AGPGameMode* Mode = Scene.World->GetAuthGameMode<AGPGameMode>();
			Mode->KillsToWin = 1;
			Mode->NotifyEnemyKilled(Scene.World->SpawnActor<AActor>());
			TestTrue(TEXT("权威 GameMode 已完成结算"), Mode->IsMatchEnded());
			TestNull(TEXT("结算时隐藏准星"), Scene.Controller->GetCombatHUDCharacter());
			TestTrue(TEXT("结算时使用普通指针"), Scene.Controller->GetMouseCursor() == EMouseCursor::Default);
			break;
		}
		default:
			break;
		}
		TestTrue(TEXT("生命周期同步清理 X 和短暂落点"), HUD->HitMarkerEndsAt == 0 && HUD->ImpactFlashes.IsEmpty());
		const FRotator KeptView = Scene.Controller->GetControlRotation();
		for (int32 Frame = 0; Frame < 4; ++Frame)
		{
			AdvanceRecoilView(Scene, 0.125f);
			TestTrue(TEXT("旧反馈不再写入控制器"), Scene.Controller->GetControlRotation().Equals(KeptView, 0.001));
		}
		if (Scenario == 2)
		{
			TestNull(TEXT("死亡 Pawn 不显示准星"), Scene.Controller->GetCombatHUDCharacter());
			TestTrue(TEXT("旧图的死亡应直接结算，战役重生另由检查点用例验证"),
				Scene.World->GetAuthGameMode<AGPGameMode>()->IsMatchEnded());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPRecoilCameraModesTest, "GPlan.Weapon.Recoil.CameraModes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPRecoilCameraModesTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	Scene.Controller->ClientSetHUD(AGPCombatHUD::StaticClass());
	AGPCombatHUD* HUD = Scene.Controller->GetHUD<AGPCombatHUD>();
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	AGPEnemyCharacter* Contact = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(600, 0, 220), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("切镜场景"), Rifle && Camera && HUD && Contact)) { return false; }

	// C++ 直接调用不依赖 UFUNCTION，单测即使通过，动画蓝图也可能找不到原来的纯函数节点。
	// 保留蓝图中已保存的函数名，通过反射调用，验证节点在切镜前后读到的确实是俯视状态。
	UFunction* TopDownQuery = Scene.Player->FindFunction(TEXT("IsTopDownCameraMode"));
	if (!TestTrue(TEXT("俯视查询保留蓝图纯函数且无输入参数"), TopDownQuery
		&& TopDownQuery->HasAllFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure)
		&& TopDownQuery->NumParms == 1)) { return false; }
	const FBoolProperty* ReturnValue = CastField<FBoolProperty>(TopDownQuery->GetReturnProperty());
	if (!TestNotNull(TEXT("俯视查询返回布尔值"), ReturnValue)) { return false; }
	auto ReadTopDown = [&]()
	{
		FStructOnScope Params(TopDownQuery);
		Scene.Player->ProcessEvent(TopDownQuery, Params.GetStructMemory());
		return ReturnValue->GetPropertyValue_InContainer(Params.GetStructMemory());
	};
	TestFalse(TEXT("动画蓝图在第一人称读取非俯视"), ReadTopDown());

	// NullRHI 下只提供屏幕尺寸和鼠标坐标。开火仍经本地玩家、UE 投影和真实即时命中。
	UGameViewportClient* ViewportClient = NewObject<UGameViewportClient>(GEngine);
	FGPRecoilTestViewport Viewport(ViewportClient);
	ViewportClient->Viewport = &Viewport;
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	LocalPlayer->ViewportClient = ViewportClient;
	LocalPlayer->Origin = FVector2D::ZeroVector;
	LocalPlayer->Size = FVector2D(1, 1);
	Scene.Controller->SetPlayer(LocalPlayer);
	ON_SCOPE_EXIT { ViewportClient->Viewport = nullptr; };

	FGPWeaponRecoilSettings& Settings = Rifle->GetRecoilForTest();
	Settings.PitchByShot.EditorCurveData.AddKey(1, 6);
	Settings.PitchByShot.EditorCurveData.AddKey(2, 11);
	Settings.BurstResetDelay = 5;
	AimTestCamera(*Camera, *Scene.Controller, FVector(0, 70, 220), FVector(600, 0, 220));
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("切镜前已有白色身体 X"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("第一人称首发抬 6°"), RecoilViewPitch(Scene), 6.0);

	Scene.Player->SetCameraMode(EGPCameraMode::ThirdPerson);
	if (!TestTrue(TEXT("已真实进入相机过渡"), Scene.Player->IsCameraTransitioning())) { return false; }
	TestNull(TEXT("过渡隐藏准星"), Scene.Controller->GetCombatHUDCharacter());
	TestEqual(TEXT("过渡同步清理尚未到期的旧 X"), HUD->HitMarkerEndsAt, 0.0);
	FireTestShot(*Scene.Player);
	Scene.CheckAmmo(this, TEXT("过渡中的一发也实际扣弹"), 1, 2);
	TestEqual(TEXT("过渡中的一发没有画面提示"), HUD->HitMarkerEndsAt, 0.0);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("过渡不施加新反馈"), RecoilViewPitch(Scene), 6.0);
	for (int32 Frame = 0; Frame < 4; ++Frame)
	{
		AdvanceRecoilView(Scene, 0.125f);
		Scene.Player->Tick(Scene.World->GetDeltaSeconds());
	}
	if (!TestFalse(TEXT("第三人称已稳定"), Scene.Player->IsCameraTransitioning())) { return false; }
	TestTrue(TEXT("第三人称稳定后恢复准星"), Scene.Controller->GetCombatHUDCharacter() == Scene.Player);
	TestEqual(TEXT("过渡后无旧回正"), RecoilViewPitch(Scene), 6.0);
	FireTestShot(*Scene.Player);
	AdvanceRecoilView(Scene, 0.125f);
	TestEqual(TEXT("第三人称的新一轮仍查首键 6°"), RecoilViewPitch(Scene), 12.0);

	// 第三发已用尽弹匣。完成切镜后用正式快照入口装入一发，保持俯视测试走同一射击链。
	FGPWeaponSnapshot Snapshot;
	if (!TestTrue(TEXT("导出真实测试槽位"), Scene.Weapons->ExportWeaponSnapshot(Snapshot))) { return false; }
	Snapshot.Slots.FindChecked(EGPWeaponType::Rifle).MagazineAmmo = 1;
	Scene.Player->SetCameraMode(EGPCameraMode::TopDown);
	for (int32 Frame = 0; Frame < 4; ++Frame)
	{
		AdvanceRecoilView(Scene, 0.125f);
		Scene.Player->Tick(Scene.World->GetDeltaSeconds());
	}
	if (!TestTrue(TEXT("俯视已稳定"), Scene.Player->IsTopDownCameraMode() && !Scene.Player->IsCameraTransitioning())) { return false; }
	TestTrue(TEXT("动画蓝图在俯视模式读取俯视"), ReadTopDown());
	TestTrue(TEXT("战斗 HUD 俯视使用十字鼠标"), Scene.Controller->GetMouseCursor() == EMouseCursor::Crosshairs);
	if (!TestTrue(TEXT("还原带一发的步枪槽位"), Scene.Weapons->RestoreWeaponSnapshot(Snapshot))) { return false; }
	Rifle = CastChecked<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	Rifle->GetRecoilForTest().PitchPerShot = 12;
	Rifle->GetRecoilForTest().YawByShot.EditorCurveData.AddKey(1, 4);
	FVector Muzzle;
	if (!TestTrue(TEXT("俯视枪口有效"), Rifle->TryGetMuzzleLocation(Muzzle))) { return false; }
	// 用正中的鼠标像素反投影到枪口高度；把敌人放在该水平射线上检验 HUD 俯视路径。
	Contact->SetActorLocation(Muzzle + FVector(550, 0, 0));
	AimTestCamera(*Camera, *Scene.Controller, Muzzle + FVector(-100, 0, 500), Contact->GetActorLocation());
	FVector MouseOrigin, MouseDirection;
	if (!TestTrue(TEXT("实际俯视鼠标反投影成功"), Scene.Player->GetWeaponAimRay(MouseOrigin, MouseDirection))) { return false; }
	const FRotator TopDownView = Scene.Controller->GetControlRotation();
	FireTestShot(*Scene.Player);
	Scene.CheckAmmo(this, TEXT("俯视射击真实耗弹"), 0, 2);
	TestEqual(TEXT("俯视准确命中，HUD 同样获得身体 X"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	AdvanceRecoilView(Scene, 0.125f);
	TestTrue(TEXT("俯视开火两轴均无后坐力"), Scene.Controller->GetControlRotation().Equals(TopDownView, 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCombatHUDLayoutTest, "GPlan.Weapon.Feedback.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCombatHUDLayoutTest::RunTest(const FString& Parameters)
{
	// 输入用视口像素；宽屏、分区和安全区都应换算为当前画布的像素。
	TestEqual(TEXT("1080p 的中心"), AGPCombatHUD::ResolveMarkerAnchor(FIntRect(0, 0, 1920, 1080),
		FVector2D::ZeroVector, false, {}).Get(FVector2D::ZeroVector), FVector2D(960, 540));
	TestEqual(TEXT("超宽屏仍以视图中心为准"), AGPCombatHUD::ResolveMarkerAnchor(FIntRect(0, 0, 3440, 1440),
		FVector2D::ZeroVector, false, {}).Get(FVector2D::ZeroVector), FVector2D(1720, 720));
	const FIntRect ViewRect(960, 20, 1920, 1060);
	const FVector2D CanvasOrigin(960, 36);
	TestEqual(TEXT("先求实际视图中心，再减画布偏移"), AGPCombatHUD::ResolveMarkerAnchor(ViewRect, CanvasOrigin,
		false, {}).Get(FVector2D::ZeroVector), FVector2D(480, 504));
	TestFalse(TEXT("俯视没有鼠标时无锚点，绘制入口不会补一个中心准星"), AGPCombatHUD::ResolveMarkerAnchor(
		ViewRect, CanvasOrigin, true, {}).IsSet());
	TestFalse(TEXT("俯视鼠标在另一个玩家视图时不画 X"), AGPCombatHUD::ResolveMarkerAnchor(
		ViewRect, CanvasOrigin, true, FVector2D(600, 500)).IsSet());
	TestEqual(TEXT("俯视 X 跟随鼠标且减去画布偏移"), AGPCombatHUD::ResolveMarkerAnchor(
		ViewRect, CanvasOrigin, true, FVector2D(1320, 420)).Get(FVector2D::ZeroVector), FVector2D(360, 384));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPCombatHUDHitscanTest, "GPlan.Weapon.Feedback.Hitscan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGPCombatHUDHitscanTest::RunTest(const FString& Parameters)
{
	FGPAmmoTestScene Scene(false, true);
	Scene.Controller->ClientSetHUD(AGPCombatHUD::StaticClass());
	AGPCombatHUD* HUD = Scene.Controller->GetHUD<AGPCombatHUD>();
	auto* Rifle = Cast<AGPTestHitscanRifle>(Scene.Weapons->GetCurrentWeapon());
	AGPEnemyCharacter* Enemy = Scene.World->SpawnActor<AGPEnemyCharacter>(FVector(550, 0, 200), FRotator::ZeroRotator);
	ACameraActor* Camera = Scene.World->SpawnActor<ACameraActor>();
	if (!TestTrue(TEXT("实际武器、战斗 HUD、敌人及测试相机"), HUD && Rifle && Enemy && Camera)) { return false; }
	const FVector View(0, 70, 220);
	AimTestCamera(*Camera, *Scene.Controller, View, FVector(500, 700, 300));
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("打空没有伪造的射程终点"), HUD->ImpactFlashes.Num(), 0);
	TestEqual(TEXT("打空不显示 X"), HUD->HitMarkerEndsAt, 0.0);
	Scene.CheckAmmo(this, TEXT("打空仍是有效射击"), 2, 2);

	AimTestCamera(*Camera, *Scene.Controller, View, Enemy->GetActorLocation());
	// 弹片先实际接触敌人，聚合伤害才溢出。已收集的落点不能越过整发成功边界。
	Rifle->SetPelletsForTest(4, 0);
	Rifle->SetBaseDamageForTest(TNumericLimits<float>::Max());
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("伤害聚合失败不提交已收集落点"), HUD->ImpactFlashes.Num(), 0);
	TestEqual(TEXT("失败也不提交 X"), HUD->HitMarkerEndsAt, 0.0);
	TestEqual(TEXT("失败整发未伤敌"), Enemy->GetHP(), 100.0f);
	Scene.CheckAmmo(this, TEXT("失败整发不耗弹"), 2, 2);

	Rifle->SetBaseDamageForTest(0);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("四颗重合仍只有一个敌人短闪"), HUD->ImpactFlashes.Num(), 1);
	TestEqual(TEXT("普通身体命中为白色标记"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	TestEqual(TEXT("零伤害接触也能提示且不扣血"), Enemy->GetHP(), 100.0f);
	Scene.CheckAmmo(this, TEXT("四弹片仍只扣一发"), 1, 2);
	Scene.World->Tick(LEVELTICK_TimeOnly, 0.125f);
	HUD->PruneImpacts(Scene.World->GetTimeSeconds());
	TestEqual(TEXT("0.10 秒火花先到期"), HUD->ImpactFlashes.Num(), 0);
	TestEqual(TEXT("0.16 秒的 X 此时仍存在"), HUD->HitMarkerType, EGPShotImpactType::EnemyBody);
	Scene.World->Tick(LEVELTICK_TimeOnly, 0.125f);
	HUD->PruneImpacts(Scene.World->GetTimeSeconds());
	TestEqual(TEXT("X 到期清除颜色"), HUD->HitMarkerType, EGPShotImpactType::Surface);
	TestEqual(TEXT("X 到期时间归零"), HUD->HitMarkerEndsAt, 0.0);

	Scene.Controller->ClientSetHUD(AHUD::StaticClass());
	TestNull(TEXT("旧地图的 HUD 没有战斗反馈类型"), Scene.Controller->GetHUD<AGPCombatHUD>());
	Rifle->SetPelletsForTest(1, 0);
	Rifle->SetBaseDamageForTest(25);
	FireTestShot(*Scene.Player);
	TestEqual(TEXT("旧 HUD 下真实开火和伤害均有效"), Enemy->GetHP(), 75.0f);
	Scene.CheckAmmo(this, TEXT("旧 HUD 下消耗末发"), 0, 2);
	return true;
}

#endif
