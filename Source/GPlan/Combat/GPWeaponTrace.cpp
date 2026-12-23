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
	if (!Shooter.GetWorld() || Muzzle.ContainsNaN() || ViewOrigin.ContainsNaN() || ViewDirection.ContainsNaN()
		|| !FMath::IsFinite(Range) || Range < 1.0) { return false; }
	const FVector ViewForward = ViewDirection.GetSafeNormal();
	if (ViewForward.IsNearlyZero()) { return false; }

	const FGPShotQuery Query(Shooter, Weapon);
	const FVector CharacterLocation = Shooter.GetActorLocation();
	FVector AimPoint;
	FVector ShotDirection;
	if (bTopDown)
	{
		if (!IntersectAimPlane(ViewOrigin, ViewForward, Muzzle.Z, AimPoint)) { return false; }
		ShotDirection = GetHorizontalShotDirection(CharacterLocation, Shooter.GetActorForwardVector(), Muzzle, AimPoint);
	}
	else
	{
		// 补上相机到枪口的距离，让第三人称准星覆盖整个枪口射程。
		const FVector ViewEnd = ViewOrigin + ViewForward * (Range + FVector::Distance(ViewOrigin, Muzzle));
		const FHitResult AimHit = Query.FindBlockingHit(ViewOrigin, ViewEnd);
		AimPoint = AimHit.bBlockingHit ? AimHit.ImpactPoint : ViewEnd;
		const FVector ToAim = AimPoint - Muzzle;
		ShotDirection = FVector::DotProduct(ToAim, ViewForward) > UE_KINDA_SMALL_NUMBER
			? ToAim.GetSafeNormal() : ViewForward;
	}
	if (ShotDirection.IsNearlyZero() || ShotDirection.ContainsNaN()) { return false; }

	// 将枪管短段的起点限制在胶囊内部，避免从相机或武器本身开始漏检薄墙。
	FVector BarrelStart = Shooter.GetCapsuleComponent()->GetComponentLocation();
	const double HalfSegment = Shooter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight_WithoutHemisphere();
	BarrelStart.Z = FMath::Clamp(Muzzle.Z, BarrelStart.Z - HalfSegment, BarrelStart.Z + HalfSegment);
	const FHitResult BarrelHit = Query.FindBlockingHit(BarrelStart, Muzzle, &OutResult.bBarrelBlocked);

	// 枪管先碰到敌人时直接采用该部位，不能从体内再向后方补打一枪。
	OutResult.Start = BarrelHit.bBlockingHit ? BarrelStart : Muzzle;
	const FVector ShotEnd = Muzzle + ShotDirection * Range;
	OutResult.Hit = BarrelHit.bBlockingHit ? BarrelHit : Query.FindBlockingHit(Muzzle, ShotEnd);
	OutResult.End = OutResult.Hit.bBlockingHit ? OutResult.Hit.ImpactPoint : ShotEnd;
#if ENABLE_DRAW_DEBUG
	if (bDebug)
	{
		constexpr float Duration = 0.75f;
		DrawDebugLine(&Query.World, ViewOrigin, AimPoint, FColor::Cyan, false, Duration);
		if (BarrelHit.bBlockingHit)
		{
			DrawDebugLine(&Query.World, BarrelStart, OutResult.End, OutResult.bBarrelBlocked ? FColor::Red : FColor::Green,
				false, Duration);
		}
		else
		{
			DrawDebugLine(&Query.World, BarrelStart, Muzzle, FColor::Yellow, false, Duration);
			DrawDebugLine(&Query.World, Muzzle, OutResult.End, OutResult.Hit.bBlockingHit ? FColor::Green : FColor::White,
				false, Duration);
		}
	}
#endif
	return true;
}
