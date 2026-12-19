//Copyright GPlan Project. All Rights Reserved.


#include "Combat/GPProjectile.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffect.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "GPlan.h"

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

void AGPProjectile::BeginPlay()
{
	Super::BeginPlay();
	BulletCollision->IgnoreActorWhenMoving(GetOwner(), true);
	BulletCollision->IgnoreActorWhenMoving(GetInstigator(), true);
	BulletCollision->OnComponentHit.AddDynamic(this, &AGPProjectile::OnHit);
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
	UAbilitySystemComponent* TargetASC = nullptr;
	if (const IAbilitySystemInterface* TargetInterface = Cast<IAbilitySystemInterface>(OtherActor))
	{
		TargetASC = TargetInterface->GetAbilitySystemComponent();
	}
	if (!TargetASC)
	{
		// 普通场景碰撞不属于 GAS 伤害目标，无需输出配置警告。
		Destroy();
		return;
	}

	// 当前没有独立阵营系统。同一 ASC 或同一非空 Controller 视为友方。
	const AController* SourceController = GetInstigatorController();
	const APawn* TargetPawn = Cast<APawn>(OtherActor);
	const bool bSameController = SourceController && TargetPawn && SourceController == TargetPawn->GetController();
	if (SourceASC == TargetASC || bSameController)
	{
		Destroy();
		return;
	}

	if (!SourceASC)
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

	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	// ASC 默认上下文可能以 PlayerState 为 Instigator。明确记录实际攻击 Pawn 与本弹丸。
	Context.AddInstigator(GetInstigator(), this);
	Context.AddSourceObject(this);
	Context.AddHitResult(Hit, true);
	const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(DamageEffectClass, 1.0f, Context);
	if (!Spec.IsValid())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 无法为目标 %s 创建伤害 Spec，GE=%s"),
			*GetNameSafe(this), *GetNameSafe(OtherActor), *GetNameSafe(DamageEffectClass.Get()));
		Destroy();
		return;
	}

	Spec.Data->SetSetByCallerMagnitude(GPGameplayTags::Data_Damage, Damage);
	SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
	UE_LOG(LogGP, Display, TEXT("[%s] GAS 命中 %s，伤害 %.1f，Instigator=%s EffectCauser=%s"),
		*GetNameSafe(this), *GetNameSafe(OtherActor), Damage, *GetNameSafe(Context.GetOriginalInstigator()),
		*GetNameSafe(Context.GetEffectCauser()));

	// 任意实际碰撞都只处理一次，不回退到旧伤害路径。
	Destroy();
}
