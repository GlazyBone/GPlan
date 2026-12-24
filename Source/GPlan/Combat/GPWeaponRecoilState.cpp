// Copyright GPlan Project. All Rights Reserved.

#include "GPWeaponRecoilState.h"
#include "GPWeaponRecoilSettings.h"

namespace
{
	double FiniteOr(double Value, double Fallback)
	{
		return FMath::IsFinite(Value) ? Value : Fallback;
	}

	/** FRuntimeFloatCurve 优先读取外部资产。横轴是本轮发序，把查询钳在首尾键之间，
	 * 因为曲线资产可能配置了循环外推，而连射超过末键应该保持末发角度。 */
	double SampleShot(const FRuntimeFloatCurve& Config, int32 Shot, double Fallback)
	{
		const FRichCurve* Curve = Config.GetRichCurveConst();
		if (!Curve || Curve->IsEmpty()) { return Fallback; }
		float First, Last;
		Curve->GetTimeRange(First, Last);
		return FiniteOr(Curve->Eval(FMath::Clamp(static_cast<float>(Shot), First, Last)), 0.0);
	}

	/** 只消耗与当前偏移反向的角度。玩家超过偏移的输入自然留在控制器上。 */
	double ConsumeOpposite(double Offset, double Look)
	{
		if (Offset > 0.0) { return FMath::Max(0.0, Offset + FMath::Min(0.0, Look)); }
		return FMath::Min(0.0, Offset + FMath::Max(0.0, Look));
	}
}

/** 本地控制器在确认整发成功时调用。只采样本发的两轴角度和时间参数，不持有武器或曲线。 */
void FGPWeaponRecoilState::AddShot(const FGPWeaponRecoilSettings& Settings, bool bAiming, double ShotTime)
{
	const double ResetDelay = FMath::Max(0.01, FiniteOr(Settings.BurstResetDelay, 0.35));
	if (ShotTime - LastShotTime >= ResetDelay) { BurstShot = 0; }
	if (BurstShot < MAX_int32) { ++BurstShot; }

	const double Scale = bAiming ? FMath::Clamp(FiniteOr(Settings.AimScale, 0.75), 0.0, 1.0) : 1.0;
	const double Pitch = FMath::Max(0.0, SampleShot(Settings.PitchByShot, BurstShot, FiniteOr(Settings.PitchPerShot, 0.0)));
	const FVector2D Degrees(Pitch * Scale, SampleShot(Settings.YawByShot, BurstShot, 0.0) * Scale);
	const double Duration = FMath::Max(0.01, FiniteOr(Settings.KickDuration, 0.05));
	const double Delay = FMath::Max(0.0, FiniteOr(Settings.RecoveryDelay, 0.18));

	// 同一游戏时刻可能成功发射多次。每发保留自己的施加区间，
	// 后一发不重分配上一发的剩余角度，也不覆盖本帧开火前已度过的回正区间。
	if (ShotTime != LastShotTime) { PreviousRecoveryStart = RecoveryStart; }
	LastShotTime = ShotTime;
	RecoveryStart = FMath::Max(RecoveryStart, ShotTime + Delay);
	if (!Degrees.IsZero())
	{
		Kicks.Add({ShotTime, Duration, 0.0, Degrees});
		RecoveryStart = FMath::Max(RecoveryStart, ShotTime + Duration);
	}
	RecoveryRate = FMath::Max(0.01, FiniteOr(Settings.RecoveryDegreesPerSecond, 12.0));
}

/** 每次控制器更新时取本帧新增的上抬角。用游戏时刻求每发已过去的比例，
 * 只交付上次之后的部分。跨过末尾时钳到 1，避免粗帧多推一截或漏掉末尾。 */
FVector2D FGPWeaponRecoilState::AdvanceKick(double Now)
{
	FVector2D Requested = FVector2D::ZeroVector;
	for (int32 Index = Kicks.Num() - 1; Index >= 0; --Index)
	{
		FKick& Kick = Kicks[Index];
		const double Alpha = FMath::Clamp((Now - Kick.StartTime) / Kick.Duration, Kick.AppliedAlpha, 1.0);
		Requested += Kick.Degrees * (Alpha - Kick.AppliedAlpha);
		Kick.AppliedAlpha = Alpha;
		if (Alpha >= 1.0) { Kicks.RemoveAtSwap(Index, EAllowShrinking::No); }
	}
	return Requested;
}

/** 控制器提交已经过视角限制的增量。裁掉的角度从未出现在镜头上，不能进回正余额。 */
void FGPWeaponRecoilState::RecordAppliedKick(const FVector2D& AppliedDegrees)
{
	RecoverableDegrees += AppliedDegrees;
}

/** 控制器在本帧上抬前提交玩家实际转过的角度。两轴独立扣除已施加的相反偏移。 */
void FGPWeaponRecoilState::CompensateLook(const FVector2D& AppliedLookDegrees)
{
	RecoverableDegrees.X = ConsumeOpposite(RecoverableDegrees.X, AppliedLookDegrees.X);
	RecoverableDegrees.Y = ConsumeOpposite(RecoverableDegrees.Y, AppliedLookDegrees.Y);
}

/** 上抬计入余额后调用。只按帧内已过等待与上抬边界的秒数向零移动，
 * 一轴回完不影响另一轴。输入开火发生在本帧游戏时刻时，仍结算开火前已过去的回正时间。 */
FVector2D FGPWeaponRecoilState::AdvanceRecovery(double Now, double DeltaSeconds)
{
	const double FrameStart = Now - DeltaSeconds;
	const double TimeBeforeShot = FMath::Max(0.0, FMath::Min(Now, LastShotTime)
		- FMath::Max(FrameStart, PreviousRecoveryStart));
	const double TimeAfterShot = FMath::Max(0.0, Now - FMath::Max(FrameStart, RecoveryStart));
	const double MaxStep = (TimeBeforeShot + TimeAfterShot) * RecoveryRate;
	const FVector2D Delta(
		-FMath::Clamp(RecoverableDegrees.X, -MaxStep, MaxStep),
		-FMath::Clamp(RecoverableDegrees.Y, -MaxStep, MaxStep));
	// 到达相机限制时，受阻的这段回正已经没有可走的空间，不留到玩家改向后补扣。
	RecoverableDegrees += Delta;
	return Delta;
}
