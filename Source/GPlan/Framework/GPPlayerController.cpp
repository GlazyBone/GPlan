//Copyright GPlan Project. All Rights Reserved.


#include "GPPlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "GameFramework/Character.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Characters/GPPlayerCharacter.h"
#include "Combat/GPWeaponBase.h"
#include "Combat/GPWeaponTypes.h"
#include "Combat/GPWeaponComponent.h"
#include "UI/GPAmmoWidget.h"
#include "UI/GPCombatHUD.h"
#include "Characters/GPCharacterBase.h"
#include "UI/GPHealthBarWidget.h"
#include "UI/GPMatchResultWidget.h"
#include "Framework/GPGameMode.h"
#include "Framework/GPPlayerState.h"
#include "Blueprint/UserWidget.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/GPGameplayTags.h"
#include "AbilitySystem/GPDodgeMotion.h"
#include "GPlan.h"

AGPPlayerController::AGPPlayerController()
{

}

void AGPPlayerController::BeginPlay()
{
	Super::BeginPlay();
	GetOnNewPawnNotifier().AddUObject(this, &AGPPlayerController::HandlePawnChanged);
	if (IsLocalController() && AmmoWidgetClass && !bMatchEnded)
	{
		AmmoWidget = CreateWidget<UGPAmmoWidget>(this, AmmoWidgetClass);
		if (AmmoWidget) { AmmoWidget->AddToViewport(); }
	}
	HandlePawnChanged(GetPawn());
	if (IsLocalController())
	{
		if (AGPGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGPGameMode>() : nullptr)
		{
			BoundGameMode = GameMode;
			GameMode->OnMatchEnded.AddUniqueDynamic(this, &AGPPlayerController::HandleMatchEnded);
			if (GameMode->IsMatchEnded())
			{
				bool bWon = false;
				int32 FinalKills = 0;
				GameMode->GetMatchResult(bWon, FinalKills);
				ShowMatchResult(bWon, FinalKills);
			}
		}
	}

	RebuildSkillBar();

	if (IsLocalController() && PlayerHealthBarClass)
	{
		PlayerHealthBar = CreateWidget<UGPHealthBarWidget>(this, PlayerHealthBarClass);
		if (PlayerHealthBar)
		{
			PlayerHealthBar->AddToViewport();
			RefreshPlayerHealthBar();
		}
	}

	//添加输入上下文映射
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext)
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

void AGPPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	// PlayerState 可能晚于 BeginPlay 到达，更换时也要让子控件重新订阅当前 ASC。
	if (HasActorBegunPlay()) { RebuildSkillBar(); }
}

void AGPPlayerController::RebuildSkillBar()
{
	if (SkillBar)
	{
		SkillBar->RemoveFromParent();
		SkillBar = nullptr;
	}

	// BeginPlay 可能已经补收结算结果，此时无需再创建战斗技能栏。
	if (!IsLocalController() || bMatchEnded || !SkillBarClass || !GetPlayerState<AGPPlayerState>()) { return; }
	SkillBar = CreateWidget<UUserWidget>(this, SkillBarClass);
	if (SkillBar) { SkillBar->AddToViewport(); }
}

void AGPPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearWeaponPresentation();
	GetOnNewPawnNotifier().RemoveAll(this);
	if (BoundGameMode.IsValid())
	{
		BoundGameMode->OnMatchEnded.RemoveDynamic(this, &AGPPlayerController::HandleMatchEnded);
	}
	if (MatchResultWidget)
	{
		MatchResultWidget->OnRestartRequested.RemoveDynamic(this, &AGPPlayerController::RequestRestart);
		MatchResultWidget->RemoveFromParent();
		MatchResultWidget = nullptr;
	}
	if (SkillBar)
	{
		SkillBar->RemoveFromParent();
		SkillBar = nullptr;
	}
	if (AmmoWidget)
	{
		AmmoWidget->SetTargetWeapons(nullptr);
		AmmoWidget->RemoveFromParent();
		AmmoWidget = nullptr;
	}
	if (PlayerHealthBar)
	{
		PlayerHealthBar->SetTargetCharacter(nullptr);
		PlayerHealthBar->RemoveFromParent();
		PlayerHealthBar = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AGPPlayerController::HandlePawnChanged(APawn* InPawn)
{
	// 重生与换 Pawn 共用这里，旧 Pawn 的角度、发序和落点提示不能进入新 Pawn。
	ClearWeaponPresentation();
	UpdatePlayerHealthBar(Cast<AGPCharacterBase>(InPawn));
	if (AmmoWidget)
	{
		AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(InPawn);
		AmmoWidget->SetTargetWeapons(!bMatchEnded && PlayerCharacter ? PlayerCharacter->GetWeaponComponent() : nullptr);
	}
}

void AGPPlayerController::UpdatePlayerHealthBar(AGPCharacterBase* InCharacter)
{
	if (!IsLocalController() || !PlayerHealthBar) { return; }
	PlayerHealthBar->SetTargetCharacter(InCharacter);
	PlayerHealthBar->SetVisibility(InCharacter ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void AGPPlayerController::RefreshPlayerHealthBar()
{
	UpdatePlayerHealthBar(Cast<AGPCharacterBase>(GetPawn()));
}

void AGPPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	//绑定按键操作
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
	{
		//跳跃
		if (JumpAction)
		{
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_Jump);
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopJumping);
		}
		//移动
		if (MoveAction)
		{
			EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AGPPlayerController::Input_Move);
		}
		//转视角
		if (LookAction)
		{
			EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AGPPlayerController::Input_Look);
		}
		//瞄准
		if (AimAction)
		{
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_StartAim);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopAim);
			EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Canceled, this, &AGPPlayerController::Input_StopAim);
		}
		//开火
		if (FireAction)
		{
			//按下开火键
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_StartFire);

			//松开开火键
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &AGPPlayerController::Input_StopFire);

			//输入取消时也停止开火
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Canceled, this, &AGPPlayerController::Input_StopFire);
		}
		if (SelectPistolAction)
		{
			EnhancedInputComponent->BindAction(SelectPistolAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_SelectPistol);
		}
		if (SelectRifleAction)
		{
			EnhancedInputComponent->BindAction(SelectRifleAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_SelectRifle);
		}
		if (SelectShotgunAction)
		{
			EnhancedInputComponent->BindAction(SelectShotgunAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_SelectShotgun);
		}
		if (CycleWeaponAction)
		{
			// 滚轮可连续两帧产生增量，每次 Triggered 都读取本帧方向。
			EnhancedInputComponent->BindAction(CycleWeaponAction, ETriggerEvent::Triggered, this, &AGPPlayerController::Input_CycleWeapon);
		}
		if (ReloadAction)
		{
			EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_Reload);
		}
		//切换相机
		if (ToggleCameraAction)
		{
			EnhancedInputComponent->BindAction(ToggleCameraAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_ToggleCamera);
		}
		if (RestartAction)
		{
			EnhancedInputComponent->BindAction(RestartAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_Restart);
		}
		if (RadialBurstAction)
		{
			EnhancedInputComponent->BindAction(RadialBurstAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_RadialBurst);
		}
		if (DodgeAction)
		{
			EnhancedInputComponent->BindAction(DodgeAction, ETriggerEvent::Started, this, &AGPPlayerController::Input_Dodge);
		}
	}

}

AGPPlayerCharacter* AGPPlayerController::GetWeaponInputCharacter() const
{
	return bMatchEnded || bRestarting ? nullptr : Cast<AGPPlayerCharacter>(GetPawn());
}

void AGPPlayerController::Input_SelectPistol()
{
	if (AGPPlayerCharacter* PlayerCharacter = GetWeaponInputCharacter()) { PlayerCharacter->SelectWeapon(EGPWeaponType::Pistol); }
}

void AGPPlayerController::Input_Reload()
{
	if (AGPPlayerCharacter* PlayerCharacter = GetWeaponInputCharacter())
	{
		PlayerCharacter->GetWeaponComponent()->RequestReload();
	}
}

void AGPPlayerController::Input_SelectRifle()
{
	if (AGPPlayerCharacter* PlayerCharacter = GetWeaponInputCharacter()) { PlayerCharacter->SelectWeapon(EGPWeaponType::Rifle); }
}

void AGPPlayerController::Input_SelectShotgun()
{
	if (AGPPlayerCharacter* PlayerCharacter = GetWeaponInputCharacter()) { PlayerCharacter->SelectWeapon(EGPWeaponType::Shotgun); }
}

void AGPPlayerController::Input_CycleWeapon(const FInputActionValue& Value)
{
	const float Delta = Value.Get<float>();
	if (Delta == 0.0f || !FMath::IsFinite(Delta)) { return; }
	if (AGPPlayerCharacter* PlayerCharacter = GetWeaponInputCharacter()) { PlayerCharacter->CycleWeapon(Delta > 0.0f); }
}

void AGPPlayerController::Input_RadialBurst()
{
	TryActivatePlayerAbility(GPGameplayTags::Ability_RadialBurst);
}

void AGPPlayerController::Input_Dodge()
{
	TryActivatePlayerAbility(GPGameplayTags::Ability_Dodge);
}

void AGPPlayerController::TryActivatePlayerAbility(const FGameplayTag& AbilityTag)
{
	if (bMatchEnded || bRestarting) { return; }
	AGPCharacterBase* ControlledCharacter = Cast<AGPCharacterBase>(GetPawn());
	if (!ControlledCharacter || ControlledCharacter->IsDead()) { return; }
	UAbilitySystemComponent* ASC = ControlledCharacter->GetAbilitySystemComponent();
	if (!ASC || ASC->GetAvatarActor() != ControlledCharacter) { return; }
	ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(AbilityTag));
}

FVector AGPPlayerController::GetDodgeDirection() const
{
	const APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn) { return FVector::ZeroVector; }

	// 同帧按下移动和闪避时，Input_Move 回调可能尚未执行。
	const UEnhancedPlayerInput* EnhancedInput = Cast<UEnhancedPlayerInput>(PlayerInput);
	const FVector2D Axes = EnhancedInput && MoveAction
		? EnhancedInput->GetActionValue(MoveAction).Get<FVector2D>() : FVector2D::ZeroVector;
	const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(ControlledPawn);
	const bool bTopDown = PlayerCharacter && PlayerCharacter->IsTopDownCameraMode();
	return GPDodgeMotion::ResolveDirection(Axes, ControlledPawn->GetControlRotation().Yaw, ControlledPawn->GetActorForwardVector(), bTopDown);
}

void AGPPlayerController::Input_Move(const FInputActionValue& Value)
{
	if (bMatchEnded) { return; }
	if (const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn()); PlayerCharacter && PlayerCharacter->IsDead()) { return; }
	//输入Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	if (APawn* ControlledPawn = GetPawn())
	{
		//找出前方方向
		const FRotator Rotation = ControlledPawn->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		//获取前方向vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		//获取右方向vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		//增加移动输入
		ControlledPawn->AddMovementInput(ForwardDirection, MovementVector.Y);
		ControlledPawn->AddMovementInput(RightDirection, MovementVector.X);
	}
}

/** 确认旋转属于本地当前 Pawn。过渡期间由角色写控制器角度，俯视也不应用镜头后坐力。 */
bool AGPPlayerController::CanApplyWeaponRecoil(const AGPPlayerCharacter& PlayerCharacter) const
{
	return IsLocalController() && GetPawn() == &PlayerCharacter && !bMatchEnded && !PlayerCharacter.IsDead()
		&& !PlayerCharacter.IsTopDownCameraMode() && !PlayerCharacter.IsCameraTransitioning();
}

/** 即时命中先完成全部射线和 Spec，再调用此入口。此时只入队，
 * 同一发既不会被新角度改变方向，也能在扣弹委托引起切枪或结算时正常清除。 */
void AGPPlayerController::QueueWeaponRecoil(const AGPPlayerCharacter& PlayerCharacter, const FGPWeaponRecoilSettings& Settings)
{
	if (!CanApplyWeaponRecoil(PlayerCharacter)) { return; }
	WeaponRecoil.AddShot(Settings, PlayerCharacter.IsAiming(), GetWorld()->GetTimeSeconds());
}

/** FireHitscan 确认整发后同步调用。俯视也接收反馈，HUD 只复制需要跨帧保留的坐标和类型。 */
void AGPPlayerController::ShowShotImpacts(const AGPPlayerCharacter& PlayerCharacter,
	TConstArrayView<FGPShotImpact> Impacts, uint32 StaticSurfaceMask)
{
	if (AGPCombatHUD* HUD = GetHUD<AGPCombatHUD>(); HUD && GetCombatHUDCharacter() == &PlayerCharacter)
	{
		HUD->ShowShotImpacts(Impacts, StaticSurfaceMask);
	}
}

/** 角色在切枪、切镜、死亡和退出时调用。旧 Pawn 的退出不能清掉新 Pawn 的提示。 */
void AGPPlayerController::ClearWeaponPresentation(const AGPPlayerCharacter& PlayerCharacter)
{
	if (GetPawn() == &PlayerCharacter) { ClearWeaponPresentation(); }
}

/** 控制器在换 Pawn、结算或退出时也调用。同步清理可覆盖同一帧清完又恢复显示的情况。 */
void AGPPlayerController::ClearWeaponPresentation()
{
	WeaponRecoil.Reset();
	if (AGPCombatHUD* HUD = GetHUD<AGPCombatHUD>()) { HUD->ClearShotImpacts(); }
}

/** 引擎每帧在输入处理后调用。先让原流程应用鼠标、相机管理器和 Pawn 旋转，
 * 再在同一控制器更新中施加后坐力。两者分开量取，可排除上抬和自动回正对压枪的干扰。 */
void AGPPlayerController::UpdateRotation(float DeltaTime)
{
	const FRotator BeforeLook = GetControlRotation();
	const FRotator LookInput = RotationInput;
	Super::UpdateRotation(DeltaTime);
	if (!WeaponRecoil.HasMotion()) { return; }

	AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn());
	if (!PlayerCharacter || !CanApplyWeaponRecoil(*PlayerCharacter))
	{
		WeaponRecoil.Reset();
		return;
	}
	if (!PlayerCameraManager || DeltaTime <= 0.0f) { return; }

	FRotator View = GetControlRotation();
	// RotationInput 已含输入灵敏度，单位是度。实际角差受原视角限制，
	// 只认与本帧鼠标同方向且不超过鼠标输入的部分，避免把相机修正当作玩家压枪。
	const auto GetLookDegrees = [](double Before, double After, double Input)
	{
		return FMath::Clamp(FMath::FindDeltaAngleDegrees(Before, After),
			FMath::Min(0.0, Input), FMath::Max(0.0, Input));
	};
	WeaponRecoil.CompensateLook(FVector2D(
		GetLookDegrees(BeforeLook.Pitch, View.Pitch, LookInput.Pitch),
		GetLookDegrees(BeforeLook.Yaw, View.Yaw, LookInput.Yaw)));

	const FRotator AfterLook = View;
	const auto AddLimitedDegrees = [this, &View](const FVector2D& Degrees)
	{
		// 角度已经是控制器坐标中的度，直接走相机管理器的轴限制，不再乘鼠标灵敏度。
		if (Degrees.X != 0.0)
		{
			View.Pitch += Degrees.X;
			PlayerCameraManager->LimitViewPitch(View, PlayerCameraManager->ViewPitchMin, PlayerCameraManager->ViewPitchMax);
		}
		if (Degrees.Y != 0.0)
		{
			View.Yaw += Degrees.Y;
			PlayerCameraManager->LimitViewYaw(View, PlayerCameraManager->ViewYawMin, PlayerCameraManager->ViewYawMax);
		}
	};

	const double Now = GetWorld()->GetTimeSeconds();
	AddLimitedDegrees(WeaponRecoil.AdvanceKick(Now));
	// 用实际角差入账。此处也处理 359° 到 0° 等跨界情况，以免回正反向绕一圈。
	WeaponRecoil.RecordAppliedKick(FVector2D(FMath::FindDeltaAngleDegrees(AfterLook.Pitch, View.Pitch),
		FMath::FindDeltaAngleDegrees(AfterLook.Yaw, View.Yaw)));
	AddLimitedDegrees(WeaponRecoil.AdvanceRecovery(Now, DeltaTime));

	if (!View.Equals(AfterLook, 0.0))
	{
		SetControlRotation(View);
		// Super 已用鼠标后的角度更新过 Pawn；仅在反馈改变角度时用最终方向同步原有角色旋转规则。
		PlayerCharacter->FaceRotation(View, DeltaTime);
	}
}

void AGPPlayerController::Input_Look(const FInputActionValue& Value)
{
	if (bMatchEnded) { return; }
	if (const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		if (PlayerCharacter->IsTopDownCameraMode()) { return; }
	}

	//输入Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	//增加Yaw和Pitch控制视角
	AddYawInput(LookAxisVector.X);
	AddPitchInput(LookAxisVector.Y);

}

void AGPPlayerController::Input_Jump()
{
	if (bMatchEnded) { return; }
	if (const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn()); PlayerCharacter && PlayerCharacter->IsDead()) { return; }
	if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
	{
		ControlledCharacter->Jump();
	}
}

void AGPPlayerController::Input_StopJumping()
{
	if (ACharacter* ControlledCharacter = Cast<ACharacter>(GetPawn()))
	{
		ControlledCharacter->StopJumping();
	}
}

void AGPPlayerController::Input_StartAim()
{
	if (bMatchEnded) { return; }
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->SetIsAiming(true);
	}
}

void AGPPlayerController::Input_StopAim()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->SetIsAiming(false);
	}
}

void AGPPlayerController::Input_StartFire()
{
	if (bMatchEnded) { return; }
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->StartWeaponFire();
	}
}

void AGPPlayerController::Input_StopFire()
{
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->StopWeaponFire();
	}
}

void AGPPlayerController::Input_ToggleCamera()
{
	if (bMatchEnded) { return; }
	if (AGPPlayerCharacter* ControlledCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		ControlledCharacter->ToggleCameraMode();
	}
}

/** Canvas 绘制、俯视光标与整发反馈共用这一个显示入口。换 Pawn 后只读取新 Pawn。 */
const AGPPlayerCharacter* AGPPlayerController::GetCombatHUDCharacter() const
{
	if (!IsLocalController() || bMatchEnded) { return nullptr; }
	const AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn());
	return IsValid(PlayerCharacter) && !PlayerCharacter->IsDead() && !PlayerCharacter->IsCameraTransitioning()
		&& IsValid(PlayerCharacter->GetWeaponComponent()->GetCurrentWeapon()) ? PlayerCharacter : nullptr;
}

/** 视口查询指针时，只替换战斗 HUD 下稳定俯视的可见鼠标形状。输入模式仍由原入口控制。 */
EMouseCursor::Type AGPPlayerController::GetMouseCursor() const
{
	const EMouseCursor::Type Cursor = Super::GetMouseCursor();
	if (Cursor != EMouseCursor::None && GetHUD<AGPCombatHUD>())
	{
		const AGPPlayerCharacter* PlayerCharacter = GetCombatHUDCharacter();
		if (PlayerCharacter && PlayerCharacter->IsTopDownCameraMode()) { return EMouseCursor::Crosshairs; }
	}
	return Cursor;
}

void AGPPlayerController::SetTopDownCursorMode(bool bEnable)
{
	if (bMatchEnded) { return; }
	bShowMouseCursor = bEnable;

	if (bEnable)
	{
		//俯视角需要可见、可移动的鼠标指针
		FInputModeGameAndUI InputMode;

		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

		SetInputMode(InputMode);
	}
	else
	{
		//第一、第三人称继续使用常规游戏输入
		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);
	}
}

void AGPPlayerController::HandleMatchEnded(bool bWon, int32 FinalKills)
{
	ShowMatchResult(bWon, FinalKills);
}

void AGPPlayerController::ShowMatchResult(bool bWon, int32 FinalKills)
{
	if (!IsLocalController() || bMatchEnded) { return; }
	bMatchEnded = true;
	ClearWeaponPresentation();
	if (AmmoWidget) { AmmoWidget->SetTargetWeapons(nullptr); }
	if (SkillBar) { SkillBar->SetVisibility(ESlateVisibility::Collapsed); }
	if (AGPPlayerCharacter* PlayerCharacter = Cast<AGPPlayerCharacter>(GetPawn()))
	{
		PlayerCharacter->StopWeaponFire();
		PlayerCharacter->SetIsAiming(false);
		if (ACharacter* ControlledCharacter = Cast<ACharacter>(PlayerCharacter))
		{
			ControlledCharacter->StopJumping();
			if (ControlledCharacter->GetCharacterMovement()) { ControlledCharacter->GetCharacterMovement()->StopMovementImmediately(); }
		}
	}
	if (MatchResultWidgetClass)
	{
		MatchResultWidget = CreateWidget<UGPMatchResultWidget>(this, MatchResultWidgetClass);
		if (MatchResultWidget)
		{
			MatchResultWidget->SetResult(bWon, FinalKills);
			MatchResultWidget->OnRestartRequested.AddUniqueDynamic(this, &AGPPlayerController::RequestRestart);
			MatchResultWidget->AddToViewport(100);
		}
	}
	else
	{
		UE_LOG(LogGP, Warning, TEXT("Match ended but MatchResultWidgetClass is not configured on %s"), *GetNameSafe(this));
	}
	bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (MatchResultWidget) { InputMode.SetWidgetToFocus(MatchResultWidget->TakeWidget()); }
	SetInputMode(InputMode);
}

void AGPPlayerController::Input_Restart()
{
	RequestRestart();
}

void AGPPlayerController::RequestRestart()
{
	if (bRestarting || !bMatchEnded || !GetWorld() || GetWorld()->GetNetMode() != NM_Standalone) { return; }
	const FString CurrentLevel = UGameplayStatics::GetCurrentLevelName(this, true);
	if (CurrentLevel.IsEmpty()) { return; }
	bRestarting = true;
	if (AGPPlayerState* State = GetPlayerState<AGPPlayerState>()) { State->ResetWeaponCheckpoints(); }
	UGameplayStatics::OpenLevel(this, FName(*CurrentLevel));
}
