// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FGPWeaponRecoilSettings;

/** 本地镜头的后坐力状态。二维角度统一用 X 表示 Pitch、Y 表示 Yaw，单位为度。 */
class FGPWeaponRecoilState
{
public:
	void AddShot(const FGPWeaponRecoilSettings& Settings, bool bAiming, double ShotTime);
	FVector2D AdvanceKick(double Now);
	void RecordAppliedKick(const FVector2D& AppliedDegrees);
	void CompensateLook(const FVector2D& AppliedLookDegrees);
	FVector2D AdvanceRecovery(double Now, double DeltaSeconds);

	bool HasMotion() const { return !Kicks.IsEmpty() || !RecoverableDegrees.IsZero(); }
	void Reset() { *this = FGPWeaponRecoilState(); }

private:
	struct FKick
	{
		double StartTime;
		double Duration;
		double AppliedAlpha;
		FVector2D Degrees;
	};

	TArray<FKick, TInlineAllocator<4>> Kicks;
	FVector2D RecoverableDegrees = FVector2D::ZeroVector;
	int32 BurstShot = 0;
	double LastShotTime = 0.0;
	double RecoveryStart = 0.0;
	double PreviousRecoveryStart = 0.0;
	double RecoveryRate = 0.0;
};
