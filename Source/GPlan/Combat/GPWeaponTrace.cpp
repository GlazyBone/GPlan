// Copyright GPlan Project. All Rights Reserved.

#include "Combat/GPWeaponTrace.h"
#include "Characters/GPEnemyDummy.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/TriggerBase.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GPlan.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace
{
	struct FGPShotQuery
	{
		const UWorld& World;
		FCollisionQueryParams Params;
		FCollisionResponseParams SceneResponses;

		FGPShotQuery(const ACharacter& Shooter, const AActor& Weapon)
			: World(*Shooter.GetWorld()), Params(SCENE_QUERY_STAT(GPWeaponTrace), false, &Shooter)
		{
			Params.AddIgnoredActor(&Weapon);
			SceneResponses.CollisionResponse.SetResponse(ECC_GameTraceChannel1, ECR_Ignore); // EnemyCharacter
			SceneResponses.CollisionResponse.SetResponse(ECC_GameTraceChannel2, ECR_Ignore); // PlayerProjectile
			SceneResponses.CollisionResponse.SetResponse(ECC_GameTraceChannel3, ECR_Ignore); // EnemyProjectile
		}

		/** 枪管短段传入 OutBarrelBlocked，额外检查初始穿入并区分场景遮挡和贴身命中。 */
		FHitResult FindBlockingHit(const FVector& Start, const FVector& End, bool* OutBarrelBlocked = nullptr) const
		{
			FHitResult SceneHit;
			FCollisionQueryParams SceneParams = Params;
			for (;;)
			{
				SceneParams.bTraceComplex = true;
				World.LineTraceSingleByChannel(SceneHit, Start, End, ECC_Visibility, SceneParams, SceneResponses);
				if (OutBarrelBlocked)
				{
					// 短段的窄扫掠同时检测简单碰撞的初始穿入。复杂场景表面仍由射线检查。
					FHitResult SweepHit;
					SceneParams.bTraceComplex = false;
					if (World.SweepSingleByChannel(SweepHit, Start, End, FQuat::Identity, ECC_Visibility,
						FCollisionShape::MakeSphere(0.1f), SceneParams, SceneResponses)
						&& (!SceneHit.bBlockingHit || SweepHit.Time < SceneHit.Time))
					{
						SceneHit = SweepHit;
					}
				}
				if (const AGPEnemyDummy* Dummy = Cast<AGPEnemyDummy>(SceneHit.GetActor());
					Dummy && SceneHit.GetComponent() == Dummy->GetCapsuleComponent())
				{
					// 兼容仍用 Pawn 对象通道的旧靶子，胶囊只在部位通道回退时生效。
					SceneParams.AddIgnoredComponent(Dummy->GetCapsuleComponent());
				}
				else if (SceneHit.GetActor() && SceneHit.GetActor()->IsA<ATriggerBase>())
				{
					SceneParams.AddIgnoredActor(SceneHit.GetActor());
				}
				else
				{
					break;
				}
			}

			FHitResult PartHit;
			World.LineTraceSingleByChannel(PartHit, Start, End, GPWeaponTrace::HitChannel, Params);
			// 部位必须比掩体更近，同距离仍由掩体挡住。
			const bool bPartFirst = PartHit.bBlockingHit
				&& (!SceneHit.bBlockingHit || PartHit.Time < SceneHit.Time - UE_SMALL_NUMBER);
			if (OutBarrelBlocked) { *OutBarrelBlocked = SceneHit.bBlockingHit && !bPartFirst; }
			return bPartFirst ? PartHit : SceneHit;
		}
	};

	bool HasQueryableShape(const USkeletalMeshComponent& Mesh, const USkeletalBodySetup& Setup)
	{
		const FBodyInstance* Body = Mesh.GetBodyInstance(Setup.BoneName, false);
		if (!Body || !Body->IsValidBodyInstance() || !CollisionEnabledHasQuery(Body->GetCollisionEnabled())) { return false; }
		for (int32 Index = 0; Index < Setup.AggGeom.GetElementCount(); ++Index)
		{
			if (CollisionEnabledHasQuery(Body->GetShapeCollisionEnabled(Index))) { return true; }
		}
		return false;
	}
}

void GPWeaponTrace::ConfigureTarget(ACharacter& Target)
{
	USkeletalMeshComponent* Mesh = Target.GetMesh();
	UCapsuleComponent* Capsule = Target.GetCapsuleComponent();
	const UPhysicsAsset* Asset = Mesh->GetPhysicsAsset();
	bool bHasBodies = false;
	bool bHasHead = false;
	if (Asset && !Asset->SkeletalBodySetups.IsEmpty())
	{
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(HitChannel, ECR_Block);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		for (const USkeletalBodySetup* Setup : Asset->SkeletalBodySetups)
		{
			if (Setup && HasQueryableShape(*Mesh, *Setup))
			{
				bHasBodies = true;
				bHasHead |= Setup->BoneName == HeadBone;
			}
		}
		if (!bHasBodies)
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	Capsule->SetCollisionResponseToChannel(HitChannel, bHasBodies ? ECR_Ignore : ECR_Block);
	if (bHasBodies && !bHasHead)
	{
		UE_LOG(LogGP, Warning, TEXT("[%s] 即时命中 Mesh 缺少可查询的 %s 物理体"), *GetNameSafe(&Target), *HeadBone.ToString());
	}
}

bool GPWeaponTrace::IntersectAimPlane(const FVector& Origin, const FVector& Direction, double Height, FVector& OutPoint)
{
	if (Origin.ContainsNaN() || Direction.ContainsNaN() || FMath::IsNearlyZero(Direction.Z)) { return false; }
	const double Distance = (Height - Origin.Z) / Direction.Z;
	if (Distance <= 0.0) { return false; }
	OutPoint = Origin + Direction * Distance;
	return !OutPoint.ContainsNaN();
}

FVector GPWeaponTrace::GetHorizontalShotDirection(const FVector& CharacterLocation, const FVector& Forward,
	const FVector& Muzzle, const FVector& AimPoint)
{
	const FVector FromMuzzle = (AimPoint - Muzzle).GetSafeNormal2D();
	const FVector FromCharacter = (AimPoint - CharacterLocation).GetSafeNormal2D();
	// 鼠标在枪口与身体之间或正好在角色中心时，使用角色侧的方向避免倒射。
	if (FromCharacter.IsNearlyZero()) { return Forward.GetSafeNormal2D(); }
	return FVector::DotProduct(FromMuzzle, FromCharacter) > 0.0 ? FromMuzzle : FromCharacter;
}

bool GPWeaponTrace::TraceShot(const ACharacter& Shooter, const AActor& Weapon, const FVector& Muzzle, double Range,
	const FVector& ViewOrigin, const FVector& ViewDirection, bool bTopDown, bool bDebug,
	FGPWeaponTraceResult& OutResult)
{
	FGPWeaponShotContext Context;
	if (!PrepareShot(Shooter, Weapon, Muzzle, Range, ViewOrigin, ViewDirection, bTopDown, Context, bDebug)) { return false; }
	TracePellet(Shooter, Weapon, Context, Context.CenterDirection, Range, OutResult);
	return true;
}

FVector GPWeaponTrace::MakeSpreadDirection(const FVector& CenterDirection, float HalfAngleRadians, bool bTopDown, FRandomStream& Random)
{
	const FVector Center = CenterDirection.GetSafeNormal();
	if (HalfAngleRadians <= 0.0f || Center.IsNearlyZero()) { return Center; }
	if (bTopDown)
	{
		return Center.RotateAngleAxis(Random.FRandRange(-FMath::RadiansToDegrees(HalfAngleRadians),
			FMath::RadiansToDegrees(HalfAngleRadians)), FVector::UpVector).GetSafeNormal2D();
	}
	// cos(theta) 均匀采样可令球冠内立体角均匀；直接均匀采 theta 会让弹片挤在轴心。
	const float CosTheta = Random.FRandRange(FMath::Cos(HalfAngleRadians), 1.0f);
	const float SinTheta = FMath::Sqrt(FMath::Max(0.0f, 1.0f - CosTheta * CosTheta));
	const float Phi = Random.FRandRange(0.0f, 2.0f * PI);
	// 在垂直于射向的平面上取两个轴。竖直瞄准时和世界上方向叉乘为零，需要备用轴。
	const FVector Right = FVector::CrossProduct(Center, FVector::UpVector).GetSafeNormal();
	const FVector BasisRight = Right.IsNearlyZero() ? FVector::RightVector : Right;
	const FVector BasisUp = FVector::CrossProduct(BasisRight, Center).GetSafeNormal();
	return (Center * CosTheta + BasisRight * (SinTheta * FMath::Cos(Phi)) + BasisUp * (SinTheta * FMath::Sin(Phi))).GetSafeNormal();
}

bool GPWeaponTrace::PrepareShot(const ACharacter& Shooter, const AActor& Weapon, const FVector& Muzzle, double Range,
	const FVector& ViewOrigin, const FVector& ViewDirection, bool bTopDown, FGPWeaponShotContext& OutContext, bool bDebug)
{
	if (!Shooter.GetWorld() || Muzzle.ContainsNaN() || ViewOrigin.ContainsNaN() || ViewDirection.ContainsNaN()
		|| !FMath::IsFinite(Range) || Range < 1.0) { return false; }
	const FVector ViewForward = ViewDirection.GetSafeNormal();
	if (ViewForward.IsNearlyZero()) { return false; }
	const FGPShotQuery Query(Shooter, Weapon);
	FVector AimPoint;
	if (bTopDown)
	{
		if (!IntersectAimPlane(ViewOrigin, ViewForward, Muzzle.Z, AimPoint)) { return false; }
		OutContext.CenterDirection = GetHorizontalShotDirection(Shooter.GetActorLocation(),
			Shooter.GetActorForwardVector(), Muzzle, AimPoint);
	}
	else
	{
		// 第三人称相机在枪口后方，选点时补上这段距离。贴脸目标落在枪口后方时沿视线发射，避免倒射。
		const FVector ViewEnd = ViewOrigin + ViewForward * (Range + FVector::Distance(ViewOrigin, Muzzle));
		const FHitResult AimHit = Query.FindBlockingHit(ViewOrigin, ViewEnd);
		AimPoint = AimHit.bBlockingHit ? AimHit.ImpactPoint : ViewEnd;
		const FVector ToAim = AimPoint - Muzzle;
		OutContext.CenterDirection = FVector::DotProduct(ToAim, ViewForward) > UE_KINDA_SMALL_NUMBER
			? ToAim.GetSafeNormal() : ViewForward;
	}
	if (OutContext.CenterDirection.IsNearlyZero() || OutContext.CenterDirection.ContainsNaN()) { return false; }
	OutContext.AimPoint = AimPoint;
	OutContext.Muzzle = Muzzle;
	// 从角色胶囊内部查到枪口。仅从枪口起算会漏掉已被枪管穿过的薄墙或敌人。
	OutContext.BarrelStart = Shooter.GetCapsuleComponent()->GetComponentLocation();
	const double HalfSegment = Shooter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight_WithoutHemisphere();
	OutContext.BarrelStart.Z = FMath::Clamp(Muzzle.Z, OutContext.BarrelStart.Z - HalfSegment, OutContext.BarrelStart.Z + HalfSegment);
	OutContext.BarrelHit = Query.FindBlockingHit(OutContext.BarrelStart, Muzzle, &OutContext.bBarrelBlocked);
	OutContext.bDebug = bDebug;
#if ENABLE_DRAW_DEBUG
	if (bDebug)
	{
		// 两段共享线每发只画一次。枪管撞墙时保留红线，后续弹片不能用绿色命中线覆盖它。
		DrawDebugLine(&Query.World, ViewOrigin, AimPoint, FColor::Cyan, false, 0.75f);
		const bool bShortHit = OutContext.BarrelHit.bBlockingHit;
		const FColor Color = bShortHit ? (OutContext.bBarrelBlocked ? FColor::Red : FColor::Green) : FColor::Yellow;
		DrawDebugLine(&Query.World, OutContext.BarrelStart, bShortHit ? OutContext.BarrelHit.ImpactPoint : Muzzle,
			Color, false, 0.75f);
	}
#endif
	return true;
}

void GPWeaponTrace::TracePellet(const ACharacter& Shooter, const AActor& Weapon, const FGPWeaponShotContext& Context,
	const FVector& Direction, double Range, FGPWeaponTraceResult& OutResult)
{
	OutResult.bBarrelBlocked = Context.bBarrelBlocked;
	if (Context.BarrelHit.bBlockingHit)
	{
		// 枪管已伸进敌人时沿用首个部位。所有弹片都到这里为止，不再穿过目标继续向后打。
		OutResult.Start = Context.BarrelStart;
		OutResult.Hit = Context.BarrelHit;
		OutResult.End = Context.BarrelHit.ImpactPoint;
		return;
	}

	const FGPShotQuery Query(Shooter, Weapon);
	const FVector End = Context.Muzzle + Direction * Range;
	OutResult.Start = Context.Muzzle;
	OutResult.Hit = Query.FindBlockingHit(Context.Muzzle, End);
	OutResult.End = OutResult.Hit.bBlockingHit ? OutResult.Hit.ImpactPoint : End;
#if ENABLE_DRAW_DEBUG
	if (Context.bDebug)
	{
		DrawDebugLine(&Query.World, Context.Muzzle, OutResult.End, OutResult.Hit.bBlockingHit ? FColor::Green : FColor::White,
			false, 0.75f);
	}
#endif
}
