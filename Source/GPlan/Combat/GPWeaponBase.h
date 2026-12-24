//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/GPWeaponRecoilSettings.h"
#include "Combat/GPWeaponTypes.h"
#include "GPWeaponBase.generated.h"

class USkeletalMeshComponent;
class AGPPlayerCharacter;
class UGPWeaponComponent;
class AGPProjectile;
class UGameplayEffect;
class USoundBase;
class UNiagaraSystem;

UCLASS()
class GPLAN_API AGPWeaponBase : public AActor
{
	GENERATED_BODY()

public:
	AGPWeaponBase();


protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	/** 枪型。现有玩家及敌人步枪沿用 Rifle。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	EGPWeaponType WeaponType = EGPWeaponType::Rifle;

	/** 玩家武器的基础弹匣容量，单位发。首次获得时装满。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "1"))
	int32 MagazineCapacity = 30;

	/** 首次获得时弹匣外的备弹数，单位发。手枪备弹无限，忽略此项。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0"))
	int32 InitialReserveAmmo = 90;

	/** 整匣换弹时间，单位秒。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Ammo", meta = (ClampMin = "0.01", Units = "s"))
	float ReloadDuration = 1.5f;

	/** 武器模型 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USkeletalMeshComponent> WeaponMesh;

	/** 武器子弹 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Fire")
	TSubclassOf<AGPProjectile> ProjectileClass;

	/** 按住开火时两次发射之间的秒数。StartFire 立即打出首发，再按此间隔触发整发射击。 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Fire")
	float FireRate = 0.15f;

	/** 枪口插槽名 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Fire")
	FName MuzzleSocketName = TEXT("Muzzle");

	/** 开枪音效 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<USoundBase> FireSound;

	/** 枪口火光粒子 */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Effects")
	TObjectPtr<UNiagaraSystem> MuzzleFire;

	/** 单颗弹丸或单条即时命中射线的身体伤害，单位 HP。头部倍率只作用于实际命中头部的射线。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Damage", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float BaseDamage = 25.0f;

	/** 玩家即时命中使用的伤害效果。实体弹丸仍读取弹丸自己的配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan")
	TSubclassOf<UGameplayEffect> HitscanDamageEffectClass;

	/** 从枪口计算的最大射程，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan", meta = (ClampMin = "1.0", Units = "cm"))
	float HitscanRange = 10000.0f;

	/** 命中目标头部物理体时的伤害倍率。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan", meta = (ClampMin = "1.0"))
	float HeadshotMultiplier = 2.0f;

	/** 一发弹药对应的即时命中射线数。默认 1 条，霰弹枪可增加弹片数，整发仍只消耗一发弹药。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan", meta = (ClampMin = "1", ClampMax = "32"))
	int32 PelletsPerShot = 1;

	/** 射线相对枪口中心方向的最大偏角，单位度。0 表示精准射击，俯视角仅左右散布。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Hitscan", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float SpreadHalfAngleDegrees = 0.0f;

	/** 玩家即时命中的本地镜头反馈。与弹片散布分开配置，首发按开火前的准星结算。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FGPWeaponRecoilSettings Recoil;

	/** 每把枪独立保存散布序列。连续开火沿用上次采样后的状态，其他武器的开火不会改动它。 */
	FRandomStream SpreadRandom;

	//内部状态
	FTimerHandle FireTimerHandle;//开火计时器

	//获取瞄准方向
	FRotator GetAimRotation() const;

	//单次开火
	void FireOnce();

	//判断是否开火
	bool bIsFiring = false;

public:
	EGPWeaponType GetWeaponType() const { return WeaponType; }
	int32 GetMagazineCapacity() const { return FMath::Max(1, MagazineCapacity); }
	int32 GetInitialReserveAmmo() const { return FMath::Max(0, InitialReserveAmmo); }
	float GetReloadDuration() const { return FMath::Max(0.01f, ReloadDuration); }

	/** 开始开火（按下左键调用） */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void StartFire();

	/** 停止开火（松开左键调用） */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void StopFire();

	//获取枪口位置
	FVector GetMuzzleLocation() const;

	/** 获取实际枪口挂点，缺少挂点时返回 false。 */
	bool TryGetMuzzleLocation(FVector& OutLocation) const;

	bool HasProjectileClass() const;

	/** 使用基础伤害发射一颗并播放枪口表现，成功生成后返回 true。 */
	bool FireSingleAt(FVector InLocation, FVector InDirection);

	/** 按指定世界位置和方向生成一颗弹丸，开火表现由调用方处理。 */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	AGPProjectile* SpawnProjectileAt(FVector InLocation, FVector InDirection, float InDamage);

	/** 单颗普通弹丸的基础伤害。 */
	float GetBaseDamage() const { return BaseDamage; }

	/** 获取武器骨骼网格体指针 */
	FORCEINLINE USkeletalMeshComponent* GetWeaponMesh() const { return WeaponMesh; }

private:
	friend class UGPWeaponComponent;

	bool FireProjectileShot(const AGPPlayerCharacter* PlayerCharacter);
	void PlayFireEffects();
};
