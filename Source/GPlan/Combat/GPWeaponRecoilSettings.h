// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "GPWeaponRecoilSettings.generated.h"

/**
 * 武器蓝图上的后坐力配置。一发霰弹和一次步枪点射都只采样一次。
 * 曲线横轴用本轮连射的发序（首发为 1），纵轴用本发增加的角度。
 * 默认两条曲线都为空、固定上抬角为零，旧枪在配置之前保持原有瞄准手感。
 * 本地控制器在确认射击成功时采样并处理压枪与回正。运行状态不存入武器配置或检查点。
 */
USTRUCT(BlueprintType)
struct FGPWeaponRecoilSettings
{
	GENERATED_BODY()

	/** 没有垂直曲线时，每发向上增加的角度。填 0 可关闭固定上抬。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.0", Units = "deg"))
	float PitchPerShot = 0.0f;

	/** 每发上抬角度。有关键帧时替代 PitchPerShot，超过最后一帧后沿用末值。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil")
	FRuntimeFloatCurve PitchByShot;

	/** 每发水平偏移角度。正值向右，负值向左，空曲线表示不偏移。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil")
	FRuntimeFloatCurve YawByShot;

	/** 瞄准状态下两个轴的后坐力倍率。1 表示与腰射相同，0 表示瞄准时关闭后坐力。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AimScale = 0.75f;

	/** 本发后坐力完全施加所需秒数，避免镜头在单帧内跳变。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.01", Units = "s"))
	float KickDuration = 0.05f;

	/** 从最近一发起计的回正等待秒数。连射时若希望持续上抬，设为大于 FireRate。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.0", Units = "s"))
	float RecoveryDelay = 0.18f;

	/** 每秒自动回收的角度。只回收玩家尚未手动压回的部分。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.01"))
	float RecoveryDegreesPerSecond = 12.0f;

	/** 两发间隔达到此秒数时，下一发从曲线第 1 发重新采样。应大于该枪的连射间隔。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = "0.01", Units = "s"))
	float BurstResetDelay = 0.35f;
};
