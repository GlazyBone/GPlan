// Copyright GPlan Project. All Rights Reserved.

#include "Characters/GPEnemyCharacter.h"
#include "Combat/GPWeaponTrace.h"
#include "AI/GPEnemyAIController.h"
#include "AbilitySystemComponent.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "GPlan.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Framework/GPGameMode.h"
#include "Engine/World.h"

AGPEnemyCharacter::AGPEnemyCharacter()
{
	AIControllerClass = AGPEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	AttributeSet = CreateDefaultSubobject<UGPAttributeSet>(TEXT("AttributeSet"));
	WeaponComponent = CreateDefaultSubobject<UGPWeaponComponent>(TEXT("WeaponComponent"));
	WeaponComponent->AttachSocketName = TEXT("GP_WeaponAttach");

	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
	GetCapsuleComponent()->SetCollisionObjectType(ECC_GameTraceChannel1);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Ignore);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	// ABP_Manny 同时检查速度和当前加速度。让寻路产生移动输入，避免追击时仍播放待机。
	GetCharacterMovement()->GetNavMovementProperties()->bUseAccelerationForPaths = true;
}

void AGPEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	GPWeaponTrace::ConfigureTarget(*this);
	InitializeAbilityActorInfo(this, AbilitySystemComponent, AttributeSet);
	if (AGPWeaponBase* Weapon = WeaponComponent->GetCurrentWeapon())
	{
		FVector Muzzle;
		if (!Weapon->HasProjectileClass() || !Weapon->TryGetMuzzleLocation(Muzzle))
		{
			UE_LOG(LogGP, Warning, TEXT("[%s] 敌人武器缺少弹丸类或有效枪口挂点"), *GetNameSafe(this));
		}
	}
}

void AGPEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	WeaponComponent->ReleaseWeapon();
	Super::EndPlay(EndPlayReason);
}

void AGPEnemyCharacter::OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser)
{
	Super::OnDeathStarted(DamageInstigator, DamageCauser);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	WeaponComponent->ReleaseWeapon();

	if (HasAuthority())
	{
		if (AGPEnemyAIController* AI = Cast<AGPEnemyAIController>(GetController()))
		{
			AI->StopEnemyAI();
		}
		if (AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>())
		{
			Mode->NotifyEnemyKilled(this);
		}
		SetLifeSpan(2.f);
	}
}
