//Copyright GPlan Project. All Rights Reserved.


#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPDamage.h"
#include "Combat/GPShotImpact.h"
#include "Combat/GPWeaponTrace.h"
#include "AbilitySystemComponent.h"
#include "Characters/GPEnemyCharacter.h"
#include "Characters/GPEnemyDummy.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GPlan.h"
#include "Characters/GPCharacterBase.h"
#include "Characters/GPPlayerCharacter.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPPlayerController.h"
#include "Framework/GPPlayerState.h"
#include "TimerManager.h"

UGPWeaponComponent::UGPWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

}


void UGPWeaponComponent::BeginPlay()
{
	Super::BeginPlay();

	AGPGameMode* Mode = GetWorld()->GetAuthGameMode<AGPGameMode>();
	const bool bPlayer = IsPlayerOwner();
	if (!bPlayer || !Mode || !Mode->IsSpawningWeaponRestorePawn()) { EquipDefaultWeapon(); }
	if (Mode && bPlayer && (bUsePlayerAmmo || bUsePlayerHitscan))
	{
		BoundGameMode = Mode;
		Mode->OnMatchEnded.AddUniqueDynamic(this, &UGPWeaponComponent::HandleMatchEnded);
	}
}

void UGPWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (AGPGameMode* Mode = BoundGameMode.Get()) { Mode->OnMatchEnded.RemoveDynamic(this, &UGPWeaponComponent::HandleMatchEnded); }
	ClearWeapons();
}


void UGPWeaponComponent::StartFire()
{
	if (const AGPCharacterBase* Character = Cast<AGPCharacterBase>(GetOwner()); Character && Character->IsDead()) { return; }
	if (CurrentWeapon)
	{
		CurrentWeapon->StartFire();
	}
}

void UGPWeaponComponent::StopFire()
{
	if (CurrentWeapon)
	{
		CurrentWeapon->StopFire();
	}
}

void UGPWeaponComponent::ReleaseWeapon()
{
	CancelReload(false);
	const bool bHadWeapon = CurrentWeapon != nullptr;
	if (IsValid(CurrentWeapon))
	{
		CurrentWeapon->StopFire();
		CurrentWeapon->Destroy();
	}
	CurrentWeapon = nullptr;
	if (bHadWeapon) { NotifyAmmoChanged(); }
}

void UGPWeaponComponent::ClearWeapons()
{
	ReleaseWeapon();
	OwnedWeapons.Reset();
}

bool UGPWeaponComponent::IsPlayerOwner() const
{
	return Cast<AGPPlayerCharacter>(GetOwner()) != nullptr;
}

bool UGPWeaponComponent::HasWeapon(EGPWeaponType Type) const
{
	return OwnedWeapons.Contains(Type);
}

bool UGPWeaponComponent::GiveWeapon(TSubclassOf<AGPWeaponBase> WeaponClass)
{
	if (!IsPlayerOwner() || !GetOwner()->HasAuthority() || !WeaponClass) { return false; }
	const AGPWeaponBase* Defaults = WeaponClass->GetDefaultObject<AGPWeaponBase>();
	const EGPWeaponType Type = Defaults->GetWeaponType();
	if (OwnedWeapons.Contains(Type)) { return false; }
	FGPWeaponSlot& Slot = OwnedWeapons.Add(Type);
	Slot.WeaponClass = WeaponClass;
	Slot.MagazineAmmo = Defaults->GetMagazineCapacity();
	Slot.ReserveAmmo = Type == EGPWeaponType::Pistol ? 0 : Defaults->GetInitialReserveAmmo();
	return true;
}

bool UGPWeaponComponent::GiveKeyWeapon(TSubclassOf<AGPWeaponBase> WeaponClass)
{
	if (!WeaponClass) { return false; }
	const EGPWeaponType Type = WeaponClass->GetDefaultObject<AGPWeaponBase>()->GetWeaponType();
	if ((Type != EGPWeaponType::Rifle && Type != EGPWeaponType::Shotgun) || !GiveWeapon(WeaponClass)) { return false; }
	if (bUsePlayerAmmo)
	{
		const AGPPlayerCharacter* Player = CastChecked<AGPPlayerCharacter>(GetOwner());
		if (AGPPlayerState* State = Player->GetPlayerState<AGPPlayerState>())
		{
			State->RecordFirstKeyWeapon(Type, OwnedWeapons.FindChecked(Type));
		}
	}
	return true;
}

bool UGPWeaponComponent::ExportWeaponSnapshot(FGPWeaponSnapshot& OutSnapshot) const
{
	if (!bUsePlayerAmmo || !IsPlayerOwner() || !GetOwner()->HasAuthority()) { return false; }
	OutSnapshot.Slots = OwnedWeapons;
	OutSnapshot.bHasEquipped = IsValid(CurrentWeapon);
	OutSnapshot.EquippedType = OutSnapshot.bHasEquipped ? CurrentWeapon->GetWeaponType() : EGPWeaponType::Pistol;
	return true;
}

bool UGPWeaponComponent::RestoreWeaponSnapshot(const FGPWeaponSnapshot& Snapshot)
{
	if (!bUsePlayerAmmo || !CanUsePlayerWeapon()) { return false; }
	// 先验证所有槽位并挂接候选，失败时不改变现有持有和计时。
	for (const auto& Entry : Snapshot.Slots)
	{
		const FGPWeaponSlot& Slot = Entry.Value;
		const AGPWeaponBase* Defaults = Slot.WeaponClass ? Slot.WeaponClass->GetDefaultObject<AGPWeaponBase>() : nullptr;
		if (!Defaults || Defaults->GetWeaponType() != Entry.Key || Slot.MagazineAmmo < 0
			|| Slot.MagazineAmmo > Defaults->GetMagazineCapacity() || Slot.ReserveAmmo < 0
			|| (Entry.Key == EGPWeaponType::Pistol && Slot.ReserveAmmo != 0))
		{
			UE_LOG(LogGP, Warning, TEXT("[%s] 武器快照槽位无效，枪型 %s"), *GetNameSafe(GetOwner()),
				*UEnum::GetValueAsString(Entry.Key));
			return false;
		}
	}
	AGPWeaponBase* Candidate = nullptr;
	if (Snapshot.bHasEquipped)
	{
		const FGPWeaponSlot* Slot = Snapshot.Slots.Find(Snapshot.EquippedType);
		if (!Slot)
		{
			UE_LOG(LogGP, Warning, TEXT("[%s] 武器快照缺少手持槽位"), *GetNameSafe(GetOwner()));
			return false;
		}
		Candidate = SpawnAttachedWeapon(Slot->WeaponClass);
		if (!Candidate) { return false; }
	}

	CancelReload(false);
	AGPWeaponBase* Previous = CurrentWeapon;
	if (IsValid(Previous)) { Previous->StopFire(); }
	OwnedWeapons = Snapshot.Slots;
	CurrentWeapon = Candidate;
	if (IsValid(Previous)) { Previous->Destroy(); }
	if (Candidate) { NotifyWeaponEquipped(); }
	else
	{
		CastChecked<AGPPlayerCharacter>(GetOwner())->HandleWeaponEquipped();
		NotifyAmmoChanged();
	}
	return true;
}

bool UGPWeaponComponent::TryEquipWeapon(EGPWeaponType Type)
{
	if (!IsPlayerOwner() || !GetOwner()->HasAuthority() || (CurrentWeapon && CurrentWeapon->GetWeaponType() == Type)) { return false; }
	const FGPWeaponSlot* Slot = OwnedWeapons.Find(Type);
	if (!Slot) { return false; }

	// 候选挂接完成之前不触碰当前枪及其 Timer。
	AGPWeaponBase* Candidate = SpawnAttachedWeapon(Slot->WeaponClass);
	if (!Candidate) { return false; }
	CancelReload(false);
	AGPWeaponBase* Previous = CurrentWeapon;
	if (IsValid(Previous)) { Previous->StopFire(); }
	CurrentWeapon = Candidate;
	if (IsValid(Previous)) { Previous->Destroy(); }
	NotifyWeaponEquipped();
	return true;
}

void UGPWeaponComponent::NotifyWeaponEquipped()
{
	if (AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(GetOwner()))
	{
		Player->HandleWeaponEquipped();
		UE_LOG(LogGP, Display, TEXT("[%s] 已装备枪型 %s"), *GetNameSafe(Player),
			*UEnum::GetValueAsString(CurrentWeapon->GetWeaponType()));
	}
	OnWeaponChanged.Broadcast(CurrentWeapon);
	// 空匣旧槽独立请求换弹，切枪不继承上一把的请求。
	int32 Magazine, Reserve;
	bool bInfinite;
	if (GetCurrentAmmo(Magazine, Reserve, bInfinite) && Magazine == 0 && RequestReload()) { return; }
	NotifyAmmoChanged();
}

void UGPWeaponComponent::NotifyAmmoChanged()
{
	if (bUsePlayerAmmo) { OnAmmoChanged.Broadcast(); }
}

bool UGPWeaponComponent::GetCurrentAmmo(int32& OutMagazine, int32& OutReserve, bool& bOutInfinite) const
{
	if (!bUsePlayerAmmo || !IsValid(CurrentWeapon)) { return false; }
	const FGPWeaponSlot* Slot = OwnedWeapons.Find(CurrentWeapon->GetWeaponType());
	if (!Slot) { return false; }
	OutMagazine = Slot->MagazineAmmo;
	OutReserve = Slot->ReserveAmmo;
	bOutInfinite = CurrentWeapon->GetWeaponType() == EGPWeaponType::Pistol;
	return true;
}

bool UGPWeaponComponent::CanUsePlayerWeapon() const
{
	const AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(GetOwner());
	return Player && Player->HasAuthority() && Player->CanUseWeapon();
}

bool UGPWeaponComponent::CanFireCurrent() const
{
	if (!bUsePlayerAmmo) { return CurrentWeapon != nullptr; }
	int32 Magazine, Reserve;
	bool bInfinite;
	return ReloadState != EGPReloadState::Reloading
		&& GetCurrentAmmo(Magazine, Reserve, bInfinite) && Magazine > 0;
}

bool UGPWeaponComponent::FirePlayerShot(AGPWeaponBase* Weapon)
{
	if (!CanUsePlayerWeapon() || Weapon != CurrentWeapon || !CanFireCurrent()) { return false; }
	AGPPlayerCharacter* Player = CastChecked<AGPPlayerCharacter>(GetOwner());
	if (Player->IsWeaponFireBlocked()) { return false; }
	if (bUsePlayerHitscan) { return FireHitscan(*Player, *Weapon); }

	const EGPWeaponType Type = Weapon->GetWeaponType();
	const TSubclassOf<AGPWeaponBase> WeaponClass = Weapon->GetClass();
	if (!Weapon->FireProjectileShot(Player)) { return false; }
	RecordPlayerShot(*Weapon, Type, WeaponClass, false);
	return true;
}

bool UGPWeaponComponent::FireHitscan(AGPPlayerCharacter& Player, AGPWeaponBase& Weapon)
{
	// 先验证整发共同配置。散布参数无效或超界时收敛到文档允许范围，避免非法方向进入物理查询。
	const float BodyDamage = Weapon.GetBaseDamage();
	UAbilitySystemComponent* Source = Player.GetAbilitySystemComponent();
	FVector Muzzle;
	if (!Source || !Weapon.HitscanDamageEffectClass || !Weapon.TryGetMuzzleLocation(Muzzle)
		|| !FMath::IsFinite(BodyDamage) || BodyDamage < 0.0f
		|| !FMath::IsFinite(Weapon.HeadshotMultiplier) || Weapon.HeadshotMultiplier < 1.0f)
	{
		return false;
	}

	const int32 PelletCount = FMath::Clamp(Weapon.PelletsPerShot, 1, 32);
	const float SpreadRadians = FMath::IsFinite(Weapon.SpreadHalfAngleDegrees)
		? FMath::DegreesToRadians(FMath::Clamp(Weapon.SpreadHalfAngleDegrees, 0.0f, 45.0f)) : 0.0f;
	const bool bTopDown = Player.IsTopDownCameraMode();
	// 视点只取一次中心方向；共享枪管短段保证枪口穿入目标时整发在同一部位终止。
	FVector ViewOrigin, ViewDirection;
	FGPWeaponShotContext Shot;
	if (!Player.GetWeaponAimRay(ViewOrigin, ViewDirection) || !GPWeaponTrace::PrepareShot(Player, Weapon, Muzzle,
		Weapon.HitscanRange, ViewOrigin, ViewDirection, bTopDown, Shot, bDebugHitscan))
	{
		return false;
	}

	// 同一敌人可能同时被命中头部和身体。首次命中只用于描述 GE 来源，伤害按实际颗数分别计算。
	// 按目标首次出现的顺序保存，等全部弹片查完再投递，避免第一颗的击杀回调改变后续碰撞结果。
	struct FTargetPelletDamage
	{
		TWeakObjectPtr<UAbilitySystemComponent> ASC;
		FHitResult FirstHit;
		int32 BodyPellets = 0;
		int32 HeadPellets = 0;
		FGameplayEffectSpecHandle Spec;
		float GetDamage(float InBodyDamage, float InHeadMultiplier) const
		{
			return InBodyDamage * (BodyPellets + HeadPellets * InHeadMultiplier);
		}
	};
	TArray<FTargetPelletDamage, TInlineAllocator<1>> Targets;
	TArray<FGPShotImpact, TInlineAllocator<32>> Impacts;
	uint32 StaticSurfaceMask = 0;
	for (int32 Index = 0; Index < PelletCount; ++Index)
	{
		FGPWeaponTraceResult Trace;
		const FVector Direction = Shot.BarrelHit.bBlockingHit ? Shot.CenterDirection
			: GPWeaponTrace::MakeSpreadDirection(Shot.CenterDirection, SpreadRadians, bTopDown, Weapon.SpreadRandom);
		GPWeaponTrace::TracePellet(Player, Weapon, Shot, Direction, Weapon.HitscanRange, Trace);
		AActor* HitActor = Trace.Hit.GetActor();
		const bool bEnemy = Cast<AGPEnemyCharacter>(HitActor) || Cast<AGPEnemyDummy>(HitActor);
		UAbilitySystemComponent* TargetASC = !Trace.bBarrelBlocked && bEnemy
			? GPDamage::FindTargetASC(HitActor, &Player, Source) : nullptr;
		const bool bHeadshot = TargetASC && Trace.Hit.BoneName == GPWeaponTrace::HeadBone
			&& Cast<USkeletalMeshComponent>(Trace.Hit.GetComponent());

		// 只复制最终阻挡点，不使用相机选点或射程终点。共享短段的完全重合落点只记一次，
		// 本条件不影响下面每颗弹片的计伤。用同索引位记录贴花资格，HUD 无需保留命中组件。
		if (Trace.Hit.bBlockingHit && (!Shot.BarrelHit.bBlockingHit || Index == 0))
		{
			const EGPShotImpactType Type = TargetASC
				? (bHeadshot ? EGPShotImpactType::EnemyHead : EGPShotImpactType::EnemyBody)
				: EGPShotImpactType::Surface;
			const int32 ImpactIndex = Impacts.Add({ Trace.Hit.ImpactPoint, Trace.Hit.ImpactNormal, Type });
			const UPrimitiveComponent* Surface = Trace.Hit.GetComponent();
			if (!bEnemy && Surface && Surface->Mobility == EComponentMobility::Static && Surface->bReceivesDecals)
			{
				StaticSurfaceMask |= uint32(1) << ImpactIndex;
			}
		}
		if (TargetASC)
		{
			FTargetPelletDamage* Entry = Targets.FindByPredicate([TargetASC](const FTargetPelletDamage& Item)
				{ return Item.ASC.Get() == TargetASC; });
			if (!Entry)
			{
				Entry = &Targets.AddDefaulted_GetRef();
				Entry->ASC = TargetASC;
				Entry->FirstHit = Trace.Hit;
			}
			if (bHeadshot) { ++Entry->HeadPellets; }
			else { ++Entry->BodyPellets; }
		}
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
		if (bDebugHitscan)
		{
			const float PelletDamage = TargetASC ? BodyDamage * (bHeadshot ? Weapon.HeadshotMultiplier : 1.0f) : 0.0f;
			UE_LOG(LogGP, Display, TEXT("[%s] 即时命中 Pellet=%d/%d %s Bone=%s Damage=%.1f BarrelBlocked=%d"),
				*GetNameSafe(&Weapon), Index + 1, PelletCount, *GetNameSafe(HitActor),
				*Trace.Hit.BoneName.ToString(), PelletDamage, Trace.bBarrelBlocked);
		}
#endif
	}
	// 查询全部结束后才准备效果；上下文保留目标第一次实际命中的部位。
	for (FTargetPelletDamage& Entry : Targets)
	{
		const float Damage = Entry.GetDamage(BodyDamage, Weapon.HeadshotMultiplier);
		// 即使配置值本身有限，乘上弹片数和爆头倍率后也可能溢出。此时整发取消，不能向 GAS 传入无穷大。
		if (!FMath::IsFinite(Damage)) { return false; }
		if (Damage <= 0.0f) { continue; }
		Entry.Spec = GPDamage::MakeSpec(*Source, &Player, Weapon, Weapon.HitscanDamageEffectClass, Damage, &Entry.FirstHit);
		if (!Entry.Spec.IsValid()) { return false; }
	}

	// 本发全部方向和 Spec 已确定，在可能广播的记账入口之前只提交一次反馈。
	// 打空和打墙同样经过这里。若委托切枪或结算，原有生命周期入口会清掉旧枪反馈。
	if (AGPPlayerController* Controller = Cast<AGPPlayerController>(Player.GetController()))
	{
		Controller->QueueWeaponRecoil(Player, Weapon.Recoil);
		Controller->ShowShotImpacts(Player, Impacts, StaticSurfaceMask);
	}

	// GE 可同步触发死亡、清区和快照；必须先扣整发弹药。委托也可能切枪，故不再读取新枪参数。
	RecordPlayerShot(Weapon, Weapon.GetWeaponType(), Weapon.GetClass(), true);
	for (const FTargetPelletDamage& Entry : Targets)
	{
		if (Entry.Spec.IsValid() && Entry.ASC.IsValid() && IsValid(Source))
		{
			Source->ApplyGameplayEffectSpecToTarget(*Entry.Spec.Data, Entry.ASC.Get());
		}
	}
	return true;
}

void UGPWeaponComponent::RecordPlayerShot(AGPWeaponBase& Weapon, EGPWeaponType Type,
	TSubclassOf<AGPWeaponBase> WeaponClass, bool bPlayEffects)
{
	int32 Magazine = INDEX_NONE;
	if (bUsePlayerAmmo)
	{
		// 生成弹丸可能触发切枪或清空。只向原枪槽位记账，并在委托前结束槽位访问。
		FGPWeaponSlot* Slot = OwnedWeapons.Find(Type);
		if (Slot && Slot->WeaponClass == WeaponClass && Slot->MagazineAmmo > 0)
		{
			Magazine = --Slot->MagazineAmmo;
		}
	}
	if (bPlayEffects) { Weapon.PlayFireEffects(); }
	if (Magazine == INDEX_NONE || CurrentWeapon != &Weapon || !IsValid(&Weapon)) { return; }
	if (Magazine == 0)
	{
		// 立即换弹会停火并推送最终状态。等待技能或备弹耗尽时仍需停火并显示空匣。
		if (RequestReload()) { return; }
		CastChecked<AGPPlayerCharacter>(GetOwner())->HandleReloadStarted();
	}
	NotifyAmmoChanged();
}

bool UGPWeaponComponent::CanReloadCurrent() const
{
	int32 Magazine, Reserve;
	bool bInfinite;
	return CanUsePlayerWeapon() && GetCurrentAmmo(Magazine, Reserve, bInfinite)
		&& Magazine < CurrentWeapon->GetMagazineCapacity() && (bInfinite || Reserve > 0);
}

bool UGPWeaponComponent::RequestReload()
{
	if (ReloadState != EGPReloadState::Idle || !CanReloadCurrent()) { return false; }
	ReloadWeapon = CurrentWeapon;
	const AGPPlayerCharacter* Player = CastChecked<AGPPlayerCharacter>(GetOwner());
	if (Player->IsWeaponReloadBlocked())
	{
		ReloadState = EGPReloadState::Waiting;
		return false;
	}
	BeginReload();
	return true;
}

void UGPWeaponComponent::BeginReload()
{
	// 调用方已确认当前枪、控制权、弹量和禁换弹状态。
	ReloadState = EGPReloadState::Reloading;
	CastChecked<AGPPlayerCharacter>(GetOwner())->HandleReloadStarted();
	GetWorld()->GetTimerManager().SetTimer(ReloadTimerHandle, this, &UGPWeaponComponent::FinishReload,
		CurrentWeapon->GetReloadDuration(), false);
	NotifyAmmoChanged();
}

void UGPWeaponComponent::HandleReloadBlockChanged(bool bBlocked)
{
	if (bBlocked && ReloadState == EGPReloadState::Reloading)
	{
		GetWorld()->GetTimerManager().ClearTimer(ReloadTimerHandle);
		ReloadState = EGPReloadState::Waiting;
		NotifyAmmoChanged();
	}
}

void UGPWeaponComponent::ResumePendingReload()
{
	if (ReloadState != EGPReloadState::Waiting) { return; }
	if (ReloadWeapon.Get() != CurrentWeapon || !CanReloadCurrent()) { CancelReload(); return; }
	if (CastChecked<AGPPlayerCharacter>(GetOwner())->IsWeaponReloadBlocked()) { return; }
	BeginReload();
}

void UGPWeaponComponent::FinishReload()
{
	const AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(GetOwner());
	if (!Player || ReloadState != EGPReloadState::Reloading || ReloadWeapon.Get() != CurrentWeapon
		|| !CanReloadCurrent() || Player->IsWeaponReloadBlocked())
	{
		CancelReload();
		return;
	}
	FGPWeaponSlot& Slot = OwnedWeapons.FindChecked(CurrentWeapon->GetWeaponType());
	const int32 Missing = CurrentWeapon->GetMagazineCapacity() - Slot.MagazineAmmo;
	const bool bInfinite = CurrentWeapon->GetWeaponType() == EGPWeaponType::Pistol;
	const int32 Transfer = bInfinite ? Missing : FMath::Min(Missing, Slot.ReserveAmmo);
	Slot.MagazineAmmo += Transfer;
	if (!bInfinite) { Slot.ReserveAmmo -= Transfer; }
	ReloadState = EGPReloadState::Idle;
	ReloadWeapon.Reset();
	TWeakObjectPtr<AGPPlayerCharacter> PlayerToRefresh = Cast<AGPPlayerCharacter>(GetOwner());
	NotifyAmmoChanged();
	if (AGPPlayerCharacter* ValidPlayer = PlayerToRefresh.Get()) { ValidPlayer->RefreshWeaponActions(); }
}

void UGPWeaponComponent::CancelReload(bool bNotify)
{
	if (ReloadState == EGPReloadState::Idle) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ReloadTimerHandle);
	ReloadState = EGPReloadState::Idle;
	ReloadWeapon.Reset();
	if (bNotify) { NotifyAmmoChanged(); }
}

void UGPWeaponComponent::HandleMatchEnded(bool bWon, int32 FinalKills)
{
	if (AGPPlayerCharacter* Player = Cast<AGPPlayerCharacter>(GetOwner())) { Player->StopWeaponFire(); }
	CancelReload();
}

bool UGPWeaponComponent::FindCycleTarget(bool bForward, EGPWeaponType& OutType) const
{
	static constexpr EGPWeaponType Order[] = { EGPWeaponType::Pistol, EGPWeaponType::Rifle, EGPWeaponType::Shotgun };
	if (!CurrentWeapon) { return false; }
	int32 CurrentIndex = INDEX_NONE;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Order); ++Index)
	{
		if (Order[Index] == CurrentWeapon->GetWeaponType()) { CurrentIndex = Index; break; }
	}
	if (CurrentIndex == INDEX_NONE) { return false; }
	const int32 Step = bForward ? 1 : -1;
	for (int32 Offset = 1; Offset < UE_ARRAY_COUNT(Order); ++Offset)
	{
		const int32 Index = (CurrentIndex + Step * Offset + UE_ARRAY_COUNT(Order)) % UE_ARRAY_COUNT(Order);
		if (OwnedWeapons.Contains(Order[Index])) { OutType = Order[Index]; return true; }
	}
	return false;
}

bool UGPWeaponComponent::GetCurrentMuzzleLocation(FVector& OutMuzzleLocation) const
{
	if (!CurrentWeapon) { return false; }

	OutMuzzleLocation = CurrentWeapon->GetMuzzleLocation();
	return true;
}

void UGPWeaponComponent::EquipDefaultWeapon()
{
	if (IsPlayerOwner())
	{
		if (GiveWeapon(DefaultWeaponClass))
		{
			TryEquipWeapon(DefaultWeaponClass->GetDefaultObject<AGPWeaponBase>()->GetWeaponType());
		}
		for (const TSubclassOf<AGPWeaponBase>& WeaponClass : AdditionalStartupWeapons)
		{
			GiveWeapon(WeaponClass);
		}
		return;
	}
	CurrentWeapon = SpawnAttachedWeapon(DefaultWeaponClass);
	if (CurrentWeapon) { NotifyWeaponEquipped(); }
}

AGPWeaponBase* UGPWeaponComponent::SpawnAttachedWeapon(TSubclassOf<AGPWeaponBase> WeaponClass)
{
	if (!WeaponClass)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 未配置 DefaultWeaponClass"), *GetNameSafe(GetOwner()));
		return nullptr;
	}

	//武器要挂到骨骼上，所以宿主必须是有 Mesh 的角色
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetMesh())
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 宿主不是有效角色"), *GetNameSafe(GetOwner()));
		return nullptr;
	}

	if (!OwnerCharacter->GetMesh()->DoesSocketExist(AttachSocketName))
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 未找到武器挂点: %s"), *GetNameSafe(GetOwner()), *AttachSocketName.ToString());
		return nullptr;
	}

	UWorld* World = GetWorld();
	if (!World) { return nullptr; }

	//归属链：Weapon.Owner = Character，Weapon.Instigator = Character（Pawn）
	//这样子弹从武器取 GetInstigator() 才能一路回到玩家 Pawn
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.Instigator = OwnerCharacter;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AGPWeaponBase* Candidate = World->SpawnActor<AGPWeaponBase>(WeaponClass, OwnerCharacter->GetActorLocation(), OwnerCharacter->GetActorRotation(), SpawnParams);

	if (!IsValid(Candidate))
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 武器生成失败"), *GetNameSafe(GetOwner()));
		return nullptr;
	}

	const bool bAttached = Candidate->AttachToComponent(OwnerCharacter->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocketName);

	if (!bAttached)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 武器附着失败"), *GetNameSafe(GetOwner()));
		Candidate->Destroy();
		return nullptr;
	}
	return Candidate;
}
