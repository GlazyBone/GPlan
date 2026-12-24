// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "AbilitySystem/GPGA_RadialBurst.h"
#include "AbilitySystem/GPGA_Dodge.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystem/GPAttributeSet.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPWeaponComponent.h"
#include "Combat/GPProjectile.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Characters/GPPlayerCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GPStoryTestTypes.generated.h"

/** 自动化测试使用的原生环射类，保留实际 GAS 激活路径。 */
UCLASS(Transient)
class UGPTestRadialBurst : public UGPGA_RadialBurst
{
	GENERATED_BODY()

public:
	UGPTestRadialBurst(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
	{
		BurstProjectileClass = AGPProjectile::StaticClass();
		BurstDamage = 37.0f;
		ProjectileCount = 4;
		SpawnRadius = 150.0f;
		CastDuration = 0.0f;
	}
};

/** 保留空弹丸配置，验证提交技能前的失败路径。 */
UCLASS(Transient)
class UGPTestUnconfiguredRadialBurst : public UGPGA_RadialBurst
{
	GENERATED_BODY()
};

/** 保持施法状态，验证环射期间仍能切枪。 */
UCLASS(Transient)
class UGPTestLongRadialBurst : public UGPTestRadialBurst
{
	GENERATED_BODY()

public:
	UGPTestLongRadialBurst(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
	{
		CastDuration = 1.0f;
	}
};

/** 通过真实动态委托记录广播时的组件状态。 */
UCLASS(Transient)
class UGPTestWeaponListener : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UGPWeaponComponent> Component;

	UPROPERTY()
	TObjectPtr<AGPWeaponBase> LastWeapon;

	int32 Count = 0;
	bool bCurrentMatched = true;
	int32 AmmoCount = 0;
	int32 LastMagazine = -1;
	int32 LastReserve = -1;
	EGPReloadState LastReloadState = EGPReloadState::Idle;

	UFUNCTION()
	void RecordAmmoChanged()
	{
		++AmmoCount;
		if (Component)
		{
			Component->GetCurrentAmmo(LastMagazine, LastReserve, bInfinite);
			LastReloadState = Component->GetReloadState();
			if (bEquipPistolOnAmmoChanged)
			{
				bEquipPistolOnAmmoChanged = false;
				Component->TryEquipWeapon(EGPWeaponType::Pistol);
			}
		}
	}
	bool bInfinite = false;
	int32 DeathCount = 0;
	bool bEquipPistolOnAmmoChanged = false;

	UPROPERTY()
	TObjectPtr<AActor> LastDamageCauser;

	UFUNCTION()
	void RecordDeath(AActor* DamageCauser)
	{
		++DeathCount;
		LastDamageCauser = DamageCauser;
	}

	UFUNCTION()
	void RecordWeaponChanged(AGPWeaponBase* NewWeapon)
	{
		++Count;
		LastWeapon = NewWeapon;
		bCurrentMatched &= Component && Component->GetCurrentWeapon() == NewWeapon;
	}
};

UCLASS(Transient)
class UGPTestInvalidDamageRadialBurst : public UGPGA_RadialBurst
{
	GENERATED_BODY()

public:
	UGPTestInvalidDamageRadialBurst(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
	{
		BurstProjectileClass = AGPProjectile::StaticClass();
		BurstDamage = -1.0f;
	}
};

UCLASS(Transient)
class AGPTestPistol : public AGPWeaponBase
{
	GENERATED_BODY()

public:
	AGPTestPistol()
	{
		WeaponType = EGPWeaponType::Pistol;
		ProjectileClass = AGPProjectile::StaticClass();
	}
	FTimerHandle GetFireTimerForTest() const { return FireTimerHandle; }
};

UCLASS(Transient)
class AGPTestShotgun : public AGPWeaponBase
{
	GENERATED_BODY()

public:
	AGPTestShotgun()
	{
		WeaponType = EGPWeaponType::Shotgun;
		ProjectileClass = AGPProjectile::StaticClass();
	}
	FTimerHandle GetFireTimerForTest() const { return FireTimerHandle; }
};

/** 静态根组件不能挂到可移动角色，用于覆盖候选枪挂接失败。 */
UCLASS(Transient)
class AGPTestStaticRifle : public AGPWeaponBase
{
	GENERATED_BODY()

public:
	AGPTestStaticRifle() { GetRootComponent()->SetMobility(EComponentMobility::Static); }
};

/** 使用玩家弹丸通道，环射出生查询应忽略在途弹丸。 */
UCLASS(Transient)
class AGPTestPlayerProjectile : public AGPProjectile
{
	GENERATED_BODY()
public:
	AGPTestPlayerProjectile() { BulletCollision->SetCollisionObjectType(ECC_GameTraceChannel2); }
};

UCLASS(Transient)
class AGPTestAmmoPistol : public AGPTestPistol
{
	GENERATED_BODY()
public:
	AGPTestAmmoPistol()
	{
		MagazineCapacity = 2;
		ReloadDuration = 0.8f;
		FireRate = 0.2f;
		ProjectileClass = AGPTestPlayerProjectile::StaticClass();
	}
};

UCLASS(Transient)
class AGPTestSingleAmmoPistol : public AGPTestAmmoPistol
{
	GENERATED_BODY()
public:
	AGPTestSingleAmmoPistol() { MagazineCapacity = 1; }
};

UCLASS(Transient)
class AGPTestAmmoRifle : public AGPWeaponBase
{
	GENERATED_BODY()
public:
	AGPTestAmmoRifle()
	{
		WeaponType = EGPWeaponType::Rifle;
		ProjectileClass = AGPTestPlayerProjectile::StaticClass();
		MagazineCapacity = 3;
		InitialReserveAmmo = 2;
		ReloadDuration = 0.8f;
		FireRate = 0.2f;
	}
	void SetProjectileForTest(bool bEnabled) { ProjectileClass = bEnabled ? AGPTestPlayerProjectile::StaticClass() : nullptr; }
	FTimerHandle GetFireTimerForTest() const { return FireTimerHandle; }
};

/** 与 GE_Damage 使用同一 Instant + SetByCaller 配置。 */
UCLASS(Transient)
class UGPTestHitscanDamage : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGPTestHitscanDamage()
	{
		DurationPolicy = EGameplayEffectDurationType::Instant;
		FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
		Modifier.Attribute = UGPAttributeSet::GetDamageAttribute();
		Modifier.ModifierOp = EGameplayModOp::Additive;
		FSetByCallerFloat Amount;
		Amount.DataTag = GPGameplayTags::Data_Damage;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
	}
};

UCLASS(Transient)
class AGPTestHitscanRifle : public AGPTestAmmoRifle
{
	GENERATED_BODY()
public:
	AGPTestHitscanRifle()
	{
		HitscanDamageEffectClass = UGPTestHitscanDamage::StaticClass();
		ProjectileClass = nullptr;
	}

	void SetHitscanEffectForTest(bool bValid)
	{
		HitscanDamageEffectClass = bValid ? UGPTestHitscanDamage::StaticClass() : nullptr;
	}
	void SetPelletsForTest(int32 Count, float SpreadDegrees)
	{
		PelletsPerShot = Count;
		SpreadHalfAngleDegrees = SpreadDegrees;
	}
	void SetSpreadSeedForTest(int32 Seed) { SpreadRandom.Initialize(Seed); }
	void SetMuzzleForTest(bool bValid) { MuzzleSocketName = bValid ? TEXT("Muzzle") : TEXT("MissingMuzzle"); }
	void SetBaseDamageForTest(float Damage) { BaseDamage = Damage; }
	FGPWeaponRecoilSettings& GetRecoilForTest() { return Recoil; }

protected:
	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		USkeletalMesh* TestMesh = NewObject<USkeletalMesh>(this);
		USkeletalMeshSocket* Socket = NewObject<USkeletalMeshSocket>(TestMesh);
		Socket->SocketName = MuzzleSocketName;
		Socket->BoneName = TEXT("TestBone");
		TestMesh->GetMeshOnlySocketList().Add(Socket);
		GetWeaponMesh()->SetSkeletalMesh(TestMesh);
	}
};

UCLASS(Transient)
class UGPTestHPChangeListener : public UObject
{
	GENERATED_BODY()
public:
	int32 Count = 0;
	UFUNCTION()
	void OnChanged(float CurrentHP, float MaxHP, float Delta) { ++Count; }
};

UCLASS(Transient)
class UGPTestDodgeInvulnerability : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGPTestDodgeInvulnerability()
	{
		DurationPolicy = EGameplayEffectDurationType::HasDuration;
		DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(0.5f));
		FInheritedTagContainer Tags;
		Tags.Added.AddTag(GPGameplayTags::State_Invulnerable);
		UTargetTagsGameplayEffectComponent* Component = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("InvulnerabilityTags"));
		GEComponents.Add(Component);
		Component->SetAndApplyTargetTagChanges(Tags);
	}
};

UCLASS(Transient)
class UGPTestDodgeCooldown : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UGPTestDodgeCooldown()
	{
		DurationPolicy = EGameplayEffectDurationType::HasDuration;
		DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(2.f));
		FInheritedTagContainer Tags;
		Tags.Added.AddTag(GPGameplayTags::Cooldown_Dodge);
		UTargetTagsGameplayEffectComponent* Component = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("CooldownTags"));
		GEComponents.Add(Component);
		Component->SetAndApplyTargetTagChanges(Tags);
	}
};

UCLASS(Transient)
class UGPTestDodge : public UGPGA_Dodge
{
	GENERATED_BODY()
public:
	UGPTestDodge(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
	{
		InvulnerabilityEffectClass = UGPTestDodgeInvulnerability::StaticClass();
		CooldownGameplayEffectClass = UGPTestDodgeCooldown::StaticClass();
		bUseAnimationDuration = false;
		DodgeDuration = 1.5f;
	}
};

UCLASS(Transient)
class UGPTestInvalidDodge : public UGPGA_Dodge
{
	GENERATED_BODY()
};

UCLASS(Transient)
class AGPTestKeyShotgun : public AGPTestShotgun
{
	GENERATED_BODY()
public:
	AGPTestKeyShotgun()
	{
		MagazineCapacity = 3;
		InitialReserveAmmo = 4;
		ReloadDuration = 0.8f;
		ProjectileClass = AGPTestPlayerProjectile::StaticClass();
	}
};

/** 用真实 BeginPlay 验证重生时默认授枪是否被跳过。 */
UCLASS(Transient)
class AGPTestCheckpointPlayer : public AGPPlayerCharacter
{
	GENERATED_BODY()
public:
	AGPTestCheckpointPlayer()
	{
		UGPWeaponComponent* Weapons = GetWeaponComponent();
		Weapons->bUsePlayerAmmo = true;
		Weapons->DefaultWeaponClass = AGPTestAmmoPistol::StaticClass();
		Weapons->AdditionalStartupWeapons = { AGPTestAmmoRifle::StaticClass() };
	}

	UPROPERTY(Transient)
	TObjectPtr<UGPTestWeaponListener> Listener;

protected:
	virtual void BeginPlay() override
	{
		UGPWeaponComponent* Weapons = GetWeaponComponent();
		USkeletalMesh* TestMesh = NewObject<USkeletalMesh>(this);
		USkeletalMeshSocket* Socket = NewObject<USkeletalMeshSocket>(TestMesh);
		Socket->SocketName = Weapons->AttachSocketName;
		Socket->BoneName = TEXT("TestBone");
		TestMesh->GetMeshOnlySocketList().Add(Socket);
		GetMesh()->SetSkeletalMesh(TestMesh);
		Listener = NewObject<UGPTestWeaponListener>(this);
		Listener->Component = Weapons;
		Weapons->OnWeaponChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordWeaponChanged);
		Weapons->OnAmmoChanged.AddUniqueDynamic(Listener, &UGPTestWeaponListener::RecordAmmoChanged);
		Super::BeginPlay();
	}
};

UCLASS(Transient)
class AGPTestHitscanCheckpointPlayer : public AGPTestCheckpointPlayer
{
	GENERATED_BODY()
public:
	AGPTestHitscanCheckpointPlayer()
	{
		UGPWeaponComponent* Weapons = GetWeaponComponent();
		Weapons->bUsePlayerHitscan = true;
		Weapons->DefaultWeaponClass = AGPTestHitscanRifle::StaticClass();
		Weapons->AdditionalStartupWeapons.Reset();
	}
};
