// Copyright GPlan Project. All Rights Reserved.

#include "AI/GPEnemyAIController.h"
#include "Characters/GPEnemyCharacter.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "Characters/GPPlayerCharacter.h"
#include "Framework/GPGameMode.h"
#include "GPlan.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Float.h"
#include "GameFramework/PlayerController.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "TimerManager.h"

namespace
{
	const FName TargetKey(TEXT("TargetActor"));
	const FName ChaseKey(TEXT("ShouldChase"));
	const FName StopDistanceKey(TEXT("StopDistance"));
	constexpr float ChaseUpdateInterval = 0.2f;
}

AGPEnemyAIController::AGPEnemyAIController()
{
	SetPerceptionComponent(*CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("EnemyPerception")));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	GetAIPerceptionComponent()->ConfigureSense(*SightConfig);
	GetAIPerceptionComponent()->SetDominantSense(UAISense_Sight::StaticClass());
}

void AGPEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	StopEnemyAI();

	AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(GetPawn());
	if (!HasAuthority() || !Enemy || Enemy != InPawn || Enemy->IsDead()) { return; }
	AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>();
	if (Mode && Mode->IsMatchEnded()) { return; }

	// 配置在接管时读取，PlacedInWorldOrSpawned 的接管可能早于角色 BeginPlay。
	if (!FMath::IsFinite(Enemy->SightRadius) || !FMath::IsFinite(Enemy->LoseSightRadius) ||
		!FMath::IsFinite(Enemy->SightHalfAngle) || !FMath::IsFinite(Enemy->StopDistance) ||
		!FMath::IsFinite(Enemy->ResumeExtraDistance) || Enemy->SightRadius <= 0.f ||
		Enemy->LoseSightRadius < Enemy->SightRadius || Enemy->SightHalfAngle < 0.f ||
		Enemy->SightHalfAngle > 180.f || Enemy->StopDistance <= 0.f || Enemy->ResumeExtraDistance < 0.f ||
		Enemy->StopDistance + Enemy->ResumeExtraDistance > Enemy->LoseSightRadius)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] AI 距离或视角配置无效，停止接管逻辑"), *GetNameSafe(Enemy));
		return;
	}
	if (!Enemy->EnemyBehaviorTree || !Enemy->EnemyBehaviorTree->BlackboardAsset)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 缺少行为树或黑板资产"), *GetNameSafe(Enemy));
		return;
	}
	UBlackboardComponent* BB = nullptr;
	if (!UseBlackboard(Enemy->EnemyBehaviorTree->BlackboardAsset, BB) || !ValidateBlackboard())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 黑板初始化失败或三键类型不匹配，TargetActor 需兼容玩家 Actor，ShouldChase 为 Bool，StopDistance 为 Float"), *GetNameSafe(Enemy));
		return;
	}
	BB->ClearValue(TargetKey);
	BB->SetValueAsBool(ChaseKey, false);
	BB->SetValueAsFloat(StopDistanceKey, Enemy->StopDistance);
	if (!RunBehaviorTree(Enemy->EnemyBehaviorTree))
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 无法启动行为树 %s"), *GetNameSafe(Enemy), *GetNameSafe(Enemy->EnemyBehaviorTree));
		StopEnemyAI();
		return;
	}

	SightConfig->SightRadius = Enemy->SightRadius;
	SightConfig->LoseSightRadius = Enemy->LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = Enemy->SightHalfAngle;
	UAIPerceptionComponent* Perception = GetAIPerceptionComponent();
	Perception->ConfigureSense(*SightConfig);
	Perception->SetSenseEnabled(UAISense_Sight::StaticClass(), true);
	Perception->RequestStimuliListenerUpdate();
	bAIActive = true;
	Perception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AGPEnemyAIController::HandleTargetPerceptionUpdated);
	BoundGameMode = Mode;
	if (Mode)
	{
		Mode->OnMatchEnded.AddUniqueDynamic(this, &AGPEnemyAIController::HandleMatchEnded);
	}

	// 复用组件可能已经记录的视野，避免重新接管时等待下一次变化。
	TArray<AActor*> Seen;
	Perception->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), Seen);
	for (AActor* Actor : Seen)
	{
		if (IsValidPlayerTarget(Actor))
		{
			AcquireTarget(Actor);
			break;
		}
	}
}

bool AGPEnemyAIController::ValidateBlackboard() const
{
	const UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB) { return false; }
	const FBlackboard::FKey Target = BB->GetKeyID(TargetKey);
	const FBlackboard::FKey Chase = BB->GetKeyID(ChaseKey);
	const FBlackboard::FKey Stop = BB->GetKeyID(StopDistanceKey);
	if (Target == FBlackboard::InvalidKey || Chase == FBlackboard::InvalidKey || Stop == FBlackboard::InvalidKey ||
		BB->GetKeyType(Target) != UBlackboardKeyType_Object::StaticClass() ||
		BB->GetKeyType(Chase) != UBlackboardKeyType_Bool::StaticClass() ||
		BB->GetKeyType(Stop) != UBlackboardKeyType_Float::StaticClass())
	{
		return false;
	}
	const FBlackboardEntry* Entry = BB->GetBlackboardAsset()->GetKey(Target);
	const UBlackboardKeyType_Object* ObjectType = Cast<UBlackboardKeyType_Object>(Entry->KeyType);
	return ObjectType && ObjectType->BaseClass && AGPPlayerCharacter::StaticClass()->IsChildOf(ObjectType->BaseClass);
}

bool AGPEnemyAIController::IsValidPlayerTarget(AActor* Actor) const
{
	const AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(Actor);
	return IsValid(Player) && !Player->IsDead() && Cast<APlayerController>(Player->GetController()) != nullptr;
}

void AGPEnemyAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!bAIActive) { return; }
	UBlackboardComponent* BB = GetBlackboardComponent();
	if (Stimulus.WasSuccessfullySensed())
	{
		if (IsValidPlayerTarget(Actor) && !BB->GetValueAsObject(TargetKey))
		{
			AcquireTarget(Actor);
		}
	}
	else if (BB->GetValueAsObject(TargetKey) == Actor)
	{
		ClearTarget();
	}
}

void AGPEnemyAIController::AcquireTarget(AActor* Actor)
{
	// 仅由已确认存活且可见的玩家感知入口调用。
	GetBlackboardComponent()->SetValueAsObject(TargetKey, Actor);
	bHasChaseDecision = false;
	SetFocus(Actor);
	UpdateChase();
	if (bAIActive && GetBlackboardComponent()->GetValueAsObject(TargetKey))
	{
		GetWorldTimerManager().SetTimer(ChaseTimer, this, &AGPEnemyAIController::UpdateChase, ChaseUpdateInterval, true);
	}
}

bool AGPEnemyAIController::ShouldChaseAtDistance(float Distance, float StopDistance, float ResumeExtraDistance, bool bHasDecision, bool bWasChasing)
{
	if (!bHasDecision || bWasChasing) { return Distance > StopDistance; }
	return Distance > StopDistance + ResumeExtraDistance;
}

void AGPEnemyAIController::UpdateChase()
{
	if (!bAIActive) { return; }
	AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(GetPawn());
	UBlackboardComponent* BB = GetBlackboardComponent();
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey)) : nullptr;
	if (!Enemy || Enemy->IsDead() || !IsValidPlayerTarget(Target))
	{
		ClearTarget();
		return;
	}
	const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Target->GetActorLocation());
	const bool bWasChasing = BB->GetValueAsBool(ChaseKey);
	const bool bShouldChase = ShouldChaseAtDistance(Distance, Enemy->StopDistance, Enemy->ResumeExtraDistance, bHasChaseDecision, bWasChasing);
	bHasChaseDecision = true;
	if (bShouldChase != bWasChasing)
	{
		BB->SetValueAsBool(ChaseKey, bShouldChase);
		if (!bShouldChase) { StopMovement(); }
	}
}

void AGPEnemyAIController::ClearTarget()
{
	GetWorldTimerManager().ClearTimer(ChaseTimer);
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	bHasChaseDecision = false;
	if (ValidateBlackboard())
	{
		UBlackboardComponent* BB = GetBlackboardComponent();
		BB->SetValueAsBool(ChaseKey, false);
		BB->ClearValue(TargetKey);
	}
}

bool AGPEnemyAIController::IsInFiringWindow(float Distance, float StopDistance, float ResumeExtraDistance, float Speed)
{
	return Distance <= StopDistance + ResumeExtraDistance && Speed <= 10.f;
}

bool AGPEnemyAIController::HasClearShot(AActor* Shooter, AActor* Weapon, AActor* Target, const FVector& Muzzle, const FVector& AimPoint)
{
	if (!Shooter || !Weapon || !Target || Muzzle.ContainsNaN() || AimPoint.ContainsNaN() ||
		(AimPoint - Muzzle).IsNearlyZero())
	{
		return false;
	}
	UWorld* World = Shooter->GetWorld();
	if (!World) { return false; }

	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyShot), false, Shooter);
	Query.AddIgnoredActor(Weapon);
	FHitResult Hit;
	// 枪口可能穿过薄墙，先检查角色中心至枪口。
	if (World->LineTraceSingleByChannel(Hit, Shooter->GetActorLocation(), Muzzle, ECC_Visibility, Query))
	{
		return false;
	}
	// 玩家胶囊可能忽略 Visibility，无阻挡也允许发射。
	return !World->LineTraceSingleByChannel(Hit, Muzzle, AimPoint, ECC_Visibility, Query) || Hit.GetActor() == Target;
}

bool AGPEnemyAIController::TryFireAtTarget()
{
	if (!HasAuthority() || !bAIActive) { return false; }
	const AGPGameMode* Mode = BoundGameMode.Get();
	AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(GetPawn());
	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!Mode || Mode->IsMatchEnded() || !Enemy || Enemy->IsDead() || !BB || BB->GetValueAsBool(ChaseKey))
	{
		return false;
	}
	AActor* Target = Cast<AActor>(BB->GetValueAsObject(TargetKey));
	if (!IsValidPlayerTarget(Target)) { return false; }
	const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Target->GetActorLocation());
	if (!IsInFiringWindow(Distance, Enemy->StopDistance, Enemy->ResumeExtraDistance, Enemy->GetVelocity().Size()))
	{
		return false;
	}
	AGPWeaponBase* Weapon = Enemy->GetWeaponComponent()->GetCurrentWeapon();
	FVector Muzzle;
	if (!IsValid(Weapon) || !Weapon->TryGetMuzzleLocation(Muzzle)) { return false; }
	const FVector AimPoint = Target->GetActorLocation();
	if (!HasClearShot(Enemy, Weapon, Target, Muzzle, AimPoint)) { return false; }
	return Weapon->FireSingleAt(Muzzle, (AimPoint - Muzzle).GetSafeNormal());
}

void AGPEnemyAIController::HandleMatchEnded(bool bWon, int32 FinalKills)
{
	StopEnemyAI();
}

void AGPEnemyAIController::StopEnemyAI()
{
	bAIActive = false;
	if (UAIPerceptionComponent* Perception = GetAIPerceptionComponent())
	{
		Perception->OnTargetPerceptionUpdated.RemoveDynamic(this, &AGPEnemyAIController::HandleTargetPerceptionUpdated);
		Perception->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
	}
	if (AGPGameMode* Mode = BoundGameMode.Get())
	{
		Mode->OnMatchEnded.RemoveDynamic(this, &AGPEnemyAIController::HandleMatchEnded);
	}
	BoundGameMode.Reset();
	if (BrainComponent) { BrainComponent->StopLogic(TEXT("Enemy AI stopped")); }
	ClearTarget();
	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		if (ValidateBlackboard()) { BB->ClearValue(StopDistanceKey); }
	}
}

void AGPEnemyAIController::OnUnPossess()
{
	Super::OnUnPossess();
	StopEnemyAI();
}

void AGPEnemyAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	StopEnemyAI();
}
