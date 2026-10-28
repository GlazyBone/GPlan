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
	if (!ProjectileClass)
	{
		UE_LOG(LogGP, Warning, TEXT("%s未配置子弹类"), *GetName());
		return;
	}

	UWorld* World = GetWorld();

	if (!World)
	{
		return;
	}

	// 获取实际枪口位置
	const FVector SpawnLocation = GetMuzzleLocation();

	FVector AimPoint;

	// 玩家角色使用统一瞄准接口：
	// 第一 / 第三人称取屏幕中心目标点，俯视角取鼠标世界目标点。
	if (const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetOwner()))
	{
		if (!PlayerCharacter->GetAimTargetLocation(AimPoint))
		{
			// 俯视角没有命中有效世界目标时，不创建没有明确瞄准方向的投射物
			UE_LOG(LogGP, Verbose, TEXT("[%s] 当前没有有效瞄准目标，取消本次射击"), *GetName());
			return;
		}
	}
	else
	{
		// 非玩家角色仍然使用现有瞄准旋转作为回退方向
		AimPoint = SpawnLocation + GetAimRotation().Vector() * 10000.0f;
	}

	// 实际弹道从枪口指向目标点
	FVector ShotDirection = (AimPoint - SpawnLocation).GetSafeNormal();

	// 防止极少数情况下枪口与目标点几乎重合
	if (ShotDirection.IsNearlyZero())
	{
		ShotDirection = GetAimRotation().Vector();
	}

	const FRotator SpawnRotation = ShotDirection.Rotation();

	//配置子弹的生成参数
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = GetInstigator();

	if (!SpawnParams.Instigator)
	{
		SpawnParams.Instigator = Cast<APawn>(GetOwner());
	}

	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	//生成子弹 Actor
	AGPProjectile* Projectile = World->SpawnActor<AGPProjectile>(ProjectileClass, SpawnLocation, SpawnRotation, SpawnParams);

	//检查生成结果
	if (!Projectile)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 子弹生成失败"), *GetName());
		return;
	}

	//向子弹注入武器伤害
	Projectile->InitProjectile(BaseDamage);

	//优先使用枪械自身的MuzzleSocket；
	//没有该Socket时使用武器Actor的变换作为回退。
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



void AGPWeaponBase::StartFire()
{
	//如果正在开火则返回
	if (bIsFiring) { return; }

	//标记为正在开火
	bIsFiring = true;

	//立刻射出第一发降低延迟
	FireOnce();

	//启动循环定时器：每隔 FireRate 秒重复执行 Fire()，直到松开扳机
	GetWorld()->GetTimerManager().SetTimer(FireTimerHandle, this, &AGPWeaponBase::FireOnce, FireRate, true);

}

void AGPWeaponBase::StopFire()
{
	//松开扳机，清除并重置开火定时器
	GetWorld()->GetTimerManager().ClearTimer(FireTimerHandle);

	//标记为停止开火
	bIsFiring = false;
}

