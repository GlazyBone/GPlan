//Copyright GPlan Project. All Rights Reserved.


#include "Combat/GPProjectile.h"
#include "Combat/GPDamage.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffect.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "GPlan.h"
#include "Characters/GPEnemyCharacter.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPCampaignDirector.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

AGPProjectile::AGPProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	BulletCollision = CreateDefaultSubobject<USphereComponent>(TEXT("Bullet"));
	BulletMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BulletMesh"));
	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	RootComponent = BulletCollision;
	BulletMesh->SetupAttachment(BulletCollision);
	BulletCollision->InitSphereRadius(5.0f);
	BulletCollision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	BulletMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovement->UpdatedComponent = BulletCollision;
	ProjectileMovement->InitialSpeed = 5000.0f;
	ProjectileMovement->MaxSpeed = 5000.0f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->ProjectileGravityScale = 0.0f;
	ProjectileMovement->bInitialVelocityInLocalSpace = true;
	InitialLifeSpan = 3.0f;
}

void AGPProjectile::InitProjectile(float InDamage)
{
	Damage = FMath::Max(0.0f, InDamage);
}

AGPProjectile* AGPProjectile::SpawnProjectile(UWorld* World, TSubclassOf<AGPProjectile> ProjectileClass,
	FVector Location, FVector Direction, float InDamage, AActor* Owner, APawn* Instigator)
{
	if (!World || !ProjectileClass || Direction.IsNearlyZero() || Direction.ContainsNaN()
		|| Location.ContainsNaN() || !FMath::IsFinite(InDamage) || InDamage < 0.0f)
	{
		return nullptr;
	}
	const FTransform Transform(Direction.Rotation(), Location);
	AGPProjectile* Projectile = World->SpawnActorDeferred<AGPProjectile>(
		ProjectileClass, Transform, Owner, Instigator, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Projectile) { return nullptr; }
	Projectile->InitProjectile(InDamage);
	UGameplayStatics::FinishSpawningActor(Projectile, Transform);
	return IsValid(Projectile) ? Projectile : nullptr;
}

bool AGPProjectile::BelongsToCampaign(const AGPCampaignDirector& Campaign) const
{
	return CampaignOwner.Get() == &Campaign;
}

void AGPProjectile::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		if (AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>())
		{
			CampaignOwner = Mode->GetEnemyProjectileCampaign(GetInstigator());
		}
	}
	BulletCollision->IgnoreActorWhenMoving(GetOwner(), true);
	BulletCollision->IgnoreActorWhenMoving(GetInstigator(), true);
	BulletCollision->OnComponentHit.AddDynamic(this, &AGPProjectile::OnHit);

	// 敌人回收后，在途弹丸仍使用发射时的伤害上下文。
	if (HasAuthority() && DamageEffectClass)
	{
		if (AGPEnemyCharacter* Enemy = Cast<AGPEnemyCharacter>(GetInstigator()))
		{
			if (UAbilitySystemComponent* Source = Enemy->GetAbilitySystemComponent())
			{
				CachedEnemySourceSpec = GPDamage::MakeSpec(*Source, Enemy, *this, DamageEffectClass, Damage);
			}
		}
	}
}

void AGPProjectile::OnHit(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	if (!HasAuthority() || bHasResolvedHit) { return; }
	// 忽略发射者附近的自身、武器和 Pawn 碰撞，不消耗弹丸。
	if (!OtherActor || OtherActor == this || OtherActor == GetOwner() || OtherActor == GetInstigator()) { return; }
	bHasResolvedHit = true;

	UAbilitySystemComponent* SourceASC = nullptr;
	if (const IAbilitySystemInterface* SourceInterface = Cast<IAbilitySystemInterface>(GetInstigator()))
	{
		SourceASC = SourceInterface->GetAbilitySystemComponent();
	}
	UAbilitySystemComponent* TargetASC = GPDamage::FindTargetASC(OtherActor, GetInstigator(), SourceASC);
	if (!TargetASC)
	{
		Destroy();
		return;
	}

	if (!SourceASC && !CachedEnemySourceSpec.IsValid())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 无法应用 GAS 伤害到 %s，发射者 %s 没有 Source ASC"),
			*GetNameSafe(this), *GetNameSafe(OtherActor), *GetNameSafe(GetInstigator()));
		Destroy();
		return;
	}
	if (!DamageEffectClass)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 命中 GAS 目标 %s，但未配置 DamageEffectClass"),
			*GetNameSafe(this), *GetNameSafe(OtherActor));
		Destroy();
		return;
	}
	if (Damage <= 0.0f)
	{
		Destroy();
		return;
	}

	FGameplayEffectSpecHandle Spec;
	if (SourceASC)
	{
		Spec = GPDamage::MakeSpec(*SourceASC, GetInstigator(), *this, DamageEffectClass, Damage, &Hit);
	}
	else
	{
		Spec = CachedEnemySourceSpec;
		Spec.Data->GetContext().AddHitResult(Hit, true);
		Spec.Data->SetSetByCallerMagnitude(GPGameplayTags::Data_Damage, Damage);
	}
	if (!Spec.IsValid())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 无法为目标 %s 创建伤害 Spec，GE=%s"),
			*GetNameSafe(this), *GetNameSafe(OtherActor), *GetNameSafe(DamageEffectClass.Get()));
		Destroy();
		return;
	}

	const FGameplayEffectContextHandle Context = Spec.Data->GetContext();
	if (SourceASC)
	{
		SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
	}
	else
	{
		TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
	UE_LOG(LogGP, Display, TEXT("[%s] GAS 命中 %s，伤害 %.1f，Instigator=%s EffectCauser=%s"),
		*GetNameSafe(this), *GetNameSafe(OtherActor), Damage, *GetNameSafe(Context.GetOriginalInstigator()),
		*GetNameSafe(Context.GetEffectCauser()));

	// 任意实际碰撞都只处理一次，不回退到旧伤害路径。
	Destroy();
}
