//Copyright GPlan Project. All Rights Reserved.


#include "Combat/GPWeaponComponent.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPDamage.h"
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
	const float BodyDamage = Weapon.GetBaseDamage();
	const float HeadDamage = BodyDamage * Weapon.HeadshotMultiplier;
	UAbilitySystemComponent* Source = Player.GetAbilitySystemComponent();
	FVector Muzzle;
	if (!Source || !Weapon.HitscanDamageEffectClass || !Weapon.TryGetMuzzleLocation(Muzzle)
		|| !FMath::IsFinite(BodyDamage) || BodyDamage < 0.0f
		|| !FMath::IsFinite(HeadDamage) || Weapon.HeadshotMultiplier < 1.0f)
	{
		return false;
	}

	FVector ViewOrigin, ViewDirection;
	FGPWeaponTraceResult Trace;
	if (!Player.GetWeaponAimRay(ViewOrigin, ViewDirection) || !GPWeaponTrace::TraceShot(Player, Weapon, Muzzle,
		Weapon.HitscanRange, ViewOrigin, ViewDirection, Player.IsTopDownCameraMode(), bDebugHitscan, Trace))
	{
		return false;
	}

	AActor* HitActor = Trace.Hit.GetActor();
	TWeakObjectPtr<UAbilitySystemComponent> Target;
	FGameplayEffectSpecHandle Spec;
	float Damage = 0.0f;
	if (!Trace.bBarrelBlocked && (Cast<AGPEnemyCharacter>(HitActor) || Cast<AGPEnemyDummy>(HitActor)))
	{
		Target = GPDamage::FindTargetASC(HitActor, &Player, Source);
		if (Target.IsValid())
		{
			Damage = Trace.Hit.BoneName == GPWeaponTrace::HeadBone && Cast<USkeletalMeshComponent>(Trace.Hit.GetComponent())
				? HeadDamage : BodyDamage;
			if (Damage > 0.0f)
			{
				Spec = GPDamage::MakeSpec(*Source, &Player, Weapon, Weapon.HitscanDamageEffectClass, Damage, &Trace.Hit);
				if (!Spec.IsValid()) { return false; }
			}
		}
	}
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	if (bDebugHitscan)
	{
		UE_LOG(LogGP, Display, TEXT("[%s] 即时命中 %s Bone=%s Damage=%.1f BarrelBlocked=%d"),
			*GetNameSafe(&Weapon), *GetNameSafe(HitActor), *Trace.Hit.BoneName.ToString(), Damage, Trace.bBarrelBlocked);
	}
#endif

	// 扣弹广播可切枪，Spec 已保存原射手、武器和命中。清区快照从扣弹后的槽位读取。
	RecordPlayerShot(Weapon, Weapon.GetWeaponType(), Weapon.GetClass(), true);
	if (Spec.IsValid() && Target.IsValid() && IsValid(Source))
	{
		Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target.Get());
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
