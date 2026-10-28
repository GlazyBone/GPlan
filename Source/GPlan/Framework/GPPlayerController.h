//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GPPlayerController.generated.h"


class UInputMappingContext;
class UInputAction;
struct FInputActionValue;

UCLASS()
class GPLAN_API AGPPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGPPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	//---输入资产配置---//
	/** 输入上下文映射IMC */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** 跳跃IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> JumpAction;

	/** 移动IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> MoveAction;

	/** 视角IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> LookAction;

	/** 瞄准IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> AimAction;

	/** 开火IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> FireAction;

	/** 切换相机IA */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> ToggleCameraAction = nullptr;

private:
	//---输入回调函数（触发时自动调用）---//
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump();
	void Input_StopJumping();
	void Input_StartAim();
	void Input_StopAim();
	void Input_StartFire();
	void Input_StopFire();
	void Input_ToggleCamera();

public:
	//根据相机模式切换鼠标光标与输入模式
	void SetTopDownCursorMode(bool bEnable);
};
