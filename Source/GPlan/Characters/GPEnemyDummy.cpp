//Copyright GPlan Project. All Rights Reserved.


#include "Characters/GPEnemyDummy.h"
#include "GPlan.h"
#include "Combat/GPHealthComponent.h"
#include "Framework/GPGameMode.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/WidgetComponent.h"
#include "UI/GPHealthBarWidget.h"

AGPEnemyDummy::AGPEnemyDummy()
{
	PrimaryActorTick.bCanEverTick = false;
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HealthBarWidgetComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBarWidget"));
	HealthBarWidgetComponent->SetupAttachment(RootComponent);
	HealthBarWidgetComponent->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBarWidgetComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HealthBarWidgetComponent->SetDrawSize(FVector2D(180.0f, 24.0f));

	// 保留旧组件对象以兼容既有蓝图，但 GAS-02 不订阅或调用其旧扣血/死亡事件。
	HealthComponent = CreateDefaultSubobject<UGPHealthComponent>(TEXT("HealthComponent"));
	HealthComponent->SetDamageHandlingEnabled(false);
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	AttributeSet = CreateDefaultSubobject<UGPAttributeSet>(TEXT("AttributeSet"));
}

void AGPEnemyDummy::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilityActorInfo(this, AbilitySystemComponent, AttributeSet);
	HealthBarWidgetComponent->SetRelativeLocation(HealthBarOffset);
	HealthBarWidgetComponent->SetWidgetClass(HealthBarWidgetClass);
	if (UGPHealthBarWidget* HealthBarWidget = Cast<UGPHealthBarWidget>(HealthBarWidgetComponent->GetUserWidgetObject()))
	{
		HealthBarWidget->SetTargetCharacter(this);
	}
}

void AGPEnemyDummy::OnDeathStarted(AActor* DamageInstigator, AActor* DamageCauser)
{
	Super::OnDeathStarted(DamageInstigator, DamageCauser);
	HealthBarWidgetComponent->SetVisibility(false, true);
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	SetActorEnableCollision(false);

	if (DeathMontage && GetMesh())
	{
		if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
		{
			AnimInstance->Montage_Play(DeathMontage);
		}
	}

	if (HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			if (AGPGameMode* GPGameMode = Cast<AGPGameMode>(World->GetAuthGameMode()))
			{
				GPGameMode->NotifyEnemyKilled(this);
			}
			else
			{
				UE_LOG(LogGP, Warning, TEXT("[%s] 未找到有效的 AGPGameMode"), *GetNameSafe(this));
			}
		}
		SetLifeSpan(2.0f);
	}
}
