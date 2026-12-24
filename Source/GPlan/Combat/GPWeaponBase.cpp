//Copyright GPlan Project. All Rights Reserved.


#include "Combat/GPWeaponBase.h"
#include "Combat/GPProjectile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "Characters/GPPlayerCharacter.h"
#include "Combat/GPWeaponComponent.h"
#include "CollisionQueryParams.h"
#include "GPlan.h"

AGPWeaponBase::AGPWeaponBase()
{
	//关闭每帧调用
	PrimaryActorTick.bCanEverTick = false;

	//创建骨骼网格体并设为根组件
	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
	RootComponent = WeaponMesh;

	//关闭武器模型碰撞
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

}

void AGPWeaponBase::BeginPlay()
{
	Super::BeginPlay();

	// 只在武器实例开始使用时初始化一次。每次开火重新用同一个种子会让弹孔反复落在原位。
	SpreadRandom.GenerateNewSeed();
}

void AGPWeaponBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	StopFire();
}

FVector AGPWeaponBase::GetMuzzleLocation() const
{
	//如果找不到枪械或枪械插槽则返回枪械位置
	if (!WeaponMesh || !WeaponMesh->DoesSocketExist(MuzzleSocketName))
	{
		return GetActorLocation();
	}

	return WeaponMesh->GetSocketLocation(MuzzleSocketName);
}

bool AGPWeaponBase::HasProjectileClass() const
{
	return ProjectileClass != nullptr;
}

bool AGPWeaponBase::TryGetMuzzleLocation(FVector& OutLocation) const
{
	if (!WeaponMesh || !WeaponMesh->DoesSocketExist(MuzzleSocketName)) { return false; }
	OutLocation = WeaponMesh->GetSocketLocation(MuzzleSocketName);
	return !OutLocation.ContainsNaN();
}

FRotator AGPWeaponBase::GetAimRotation() const
{
	//获取武器的持有者
	const APawn* OwningPawn = Cast<APawn>(GetOwner());


	if (!OwningPawn)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 未找到武器持有者"), *GetName());

		return GetActorRotation();
	}

	return OwningPawn->GetBaseAimRotation();

}

void AGPWeaponBase::FireOnce()
{
	if (!GetWorld()) { return; }
	const AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(GetOwner());
	if (UGPWeaponComponent* Weapons = Player ? Player->GetWeaponComponent() : nullptr;
		Weapons && (Weapons->bUsePlayerHitscan || Weapons->UsesPlayerAmmo()))
	{
		Weapons->FirePlayerShot(this);
		return;
	}
	FireProjectileShot(Player);
}

bool AGPWeaponBase::FireProjectileShot(const AGPPlayerCharacter* PlayerCharacter)
{
	if (!ProjectileClass)
	{
		UE_LOG(LogGP, Warning, TEXT("%s未配置子弹类"), *GetName());
		return false;
	}

	//获取实际枪口位置
	const FVector SpawnLocation = GetMuzzleLocation();

	//初始化射击方向
	FVector ShotDirection = FVector::ZeroVector;

	if (PlayerCharacter)
	{
		FVector AimPoint;

		//通过角色统一瞄准接口获取世界瞄准点
		if (!PlayerCharacter->GetAimTargetLocation(AimPoint))
		{
			//俯视角没有命中有效世界目标时，不生成投射物
			UE_LOG(LogGP, Verbose, TEXT("[%s] 当前没有有效瞄准目标，取消本次射击"), *GetName());
			return false;
		}

		if (PlayerCharacter->IsTopDownCameraMode())
		{
			//从实际枪口位置指向鼠标目标点，只保留水平分量
			FVector ToAimFromMuzzle = AimPoint - SpawnLocation;
			ToAimFromMuzzle.Z = 0.0f;

			//从角色中心指向鼠标目标点，用于识别“鼠标点在了枪口与身体之间”的贴身情况
			FVector ToAimFromCharacter = AimPoint - PlayerCharacter->GetActorLocation();
			ToAimFromCharacter.Z = 0.0f;

			//若鼠标落在枪口后方/内侧（两个向量点积 <= 0），改沿“角色中心→鼠标”方向发射，避免子弹倒穿自己身体
			if (!ToAimFromCharacter.IsNearlyZero() && FVector::DotProduct(ToAimFromMuzzle, ToAimFromCharacter) <= 0.0f)
			{
				ShotDirection = ToAimFromCharacter;
			}
			else
			{
				ShotDirection = ToAimFromMuzzle;
			}
		}
	}
	else
	{
		//非玩家角色：使用现有瞄准旋转作为发射方向
		ShotDirection = GetAimRotation().Vector();
	}

	//将方向向量归一化，得到单位方向
	ShotDirection = ShotDirection.GetSafeNormal();


	//防止目标点与角色或枪口位置重合，导致方向向量为零
	if (ShotDirection.IsNearlyZero())
	{
		//俯视角使用角色自身的水平前方向作为回退
		if (PlayerCharacter && PlayerCharacter->IsTopDownCameraMode())
		{
			ShotDirection = PlayerCharacter->GetActorForwardVector();
			ShotDirection.Z = 0.0f;
		}
		else
		{
			ShotDirection = GetAimRotation().Vector();
		}

		ShotDirection = ShotDirection.GetSafeNormal();
	}

	return FireSingleAt(SpawnLocation, ShotDirection);
}

bool AGPWeaponBase::FireSingleAt(FVector InLocation, FVector InDirection)
{
	if (!SpawnProjectileAt(InLocation, InDirection, BaseDamage)) { return false; }
	PlayFireEffects();
	return true;
}

void AGPWeaponBase::PlayFireEffects()
{
	//获取枪口世界变换，用于播放枪口音效和特效
	FTransform MuzzleTransform = GetActorTransform();

	if (WeaponMesh && WeaponMesh->DoesSocketExist(MuzzleSocketName))
	{
		MuzzleTransform = WeaponMesh->GetSocketTransform(MuzzleSocketName, RTS_World);
	}
	//播放枪声：在枪口位置发声。
	if (FireSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FireSound, MuzzleTransform.GetLocation(), MuzzleTransform.Rotator(),
			1.0f, 1.0f, 0.0f, nullptr, nullptr, this, nullptr);
	}

	//播放枪口火光：使用枪口的世界位置和旋转。
	if (MuzzleFire)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, MuzzleFire, MuzzleTransform.GetLocation(),
			MuzzleTransform.Rotator(), FVector::OneVector, true, true, ENCPoolMethod::None, true);
	}
}

AGPProjectile* AGPWeaponBase::SpawnProjectileAt(FVector InLocation, FVector InDirection, float InDamage)
{
	return AGPProjectile::SpawnProjectile(GetWorld(), ProjectileClass, InLocation, InDirection,
		InDamage, this, Cast<APawn>(GetOwner()));
}



void AGPWeaponBase::StartFire()
{
	//如果正在开火则返回
	if (bIsFiring) { return; }

	//标记为正在开火
	bIsFiring = true;

	//立刻射出第一发降低延迟
	FireOnce();

	//启动循环定时器（Timer回调）：每隔FireRate秒重复执行 Fire()，直到松开扳机
	// 首发可能打空弹匣并同步停火。
	if (bIsFiring)
	{
		GetWorld()->GetTimerManager().SetTimer(FireTimerHandle, this, &AGPWeaponBase::FireOnce, FireRate, true);
	}

}

void AGPWeaponBase::StopFire()
{
	//松开扳机，清除并重置开火定时器
	GetWorld()->GetTimerManager().ClearTimer(FireTimerHandle);

	//标记为停止开火
	bIsFiring = false;
}
