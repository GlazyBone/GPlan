// Copyright GPlan Project. All Rights Reserved.

#include "UI/GPCombatHUD.h"
#include "BatchedElements.h"
#include "CanvasItem.h"
#include "Characters/GPPlayerCharacter.h"
#include "Components/DecalComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Framework/GPPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "SceneView.h"

namespace
{
	constexpr double SurfaceFlashSeconds = 0.45;
	constexpr double EnemyFlashSeconds = 0.10;
	constexpr int32 MaxFlashes = 64;
	constexpr int32 MaxEffectsPerShot = 8;
	constexpr int32 MaxSurfaceDecals = 32;
	constexpr int32 MaxEnemyEffects = 24;

	bool IsInView(const FIntRect& Rect, const FVector2D& Point)
	{
		return Point.X >= Rect.Min.X && Point.Y >= Rect.Min.Y && Point.X < Rect.Max.X && Point.Y < Rect.Max.Y;
	}

	/** 用画布自带的白纹理填充小圆，颜色和透明度由顶点提供。 */
	void DrawImpactDisc(FCanvas& Canvas, const FVector2D& Center, float Radius, const FLinearColor& Color)
	{
		FCanvasNGonItem Disc(Center, FVector2D(Radius, Radius), 12, Color);
		Disc.BlendMode = SE_BLEND_Translucent;
		Canvas.DrawItem(Disc);
	}
}

/** 输入和投影共用视口像素坐标。俯视只有有效且位于本玩家画面的鼠标位置才能承载 X。 */
TOptional<FVector2D> AGPCombatHUD::ResolveMarkerAnchor(const FIntRect& ViewRect, const FVector2D& CanvasOrigin,
	bool bTopDown, const TOptional<FVector2D>& MousePosition)
{
	if (bTopDown)
	{
		if (!MousePosition || !IsInView(ViewRect, *MousePosition)) { return {}; }
		return *MousePosition - CanvasOrigin;
	}
	return FVector2D(ViewRect.Min) + FVector2D(ViewRect.Size()) * 0.5 - CanvasOrigin;
}

/** 视口每帧提供玩家画布。第一、第三人称画在视图中心，俯视由控制器保留原鼠标输入并提供光标。 */
void AGPCombatHUD::DrawHUD()
{
	Super::DrawHUD();

	const AGPPlayerController* Controller = Cast<AGPPlayerController>(GetOwningPlayerController());
	const AGPPlayerCharacter* Character = Controller ? Controller->GetCombatHUDCharacter() : nullptr;
	if (!Character)
	{
		ClearShotImpacts();
		return;
	}
	if (!Canvas->SceneView || Canvas->ClipX <= 0 || Canvas->ClipY <= 0) { return; }

	// 视图矩形和鼠标坐标以整个视口为原点。UE 已给 Canvas 加上玩家视图偏移和安全区平移，
	// 因此绘制点需要减去这两个偏移，才能落在真实视图中心。缩放使用物理画布高度而非 UMG DPI。
	const FIntRect& ViewRect = Canvas->SceneView->UnscaledViewRect;
	const FVector Origin = Canvas->Canvas->GetTransform().GetOrigin();
	const FVector2D CanvasOrigin(Origin.X, Origin.Y);
	const float Scale = FMath::Max(0.5f, ViewRect.Height() / 1080.0f);

	const double Now = GetWorld()->GetTimeSeconds();
	PruneImpacts(Now);
	DrawImpactFlashes(ViewRect, CanvasOrigin, Scale, Now);

	const bool bTopDown = Character->IsTopDownCameraMode();
	TOptional<FVector2D> MousePosition;
	FVector2D Mouse;
	if (bTopDown && HitMarkerEndsAt > Now && Controller->GetMousePosition(Mouse.X, Mouse.Y))
	{
		MousePosition = Mouse;
	}
	const TOptional<FVector2D> Anchor = ResolveMarkerAnchor(ViewRect, CanvasOrigin, bTopDown, MousePosition);
	if (Anchor)
	{
		if (!bTopDown) { DrawCrosshair(*Anchor, Scale); }
		if (HitMarkerEndsAt > Now) { DrawHitMarker(*Anchor, Scale); }
	}
}

/** 先画深色轮廓，再画较窄的四条短臂。两层共用端点，缩小时仍保留至少一像素的边距。 */
void AGPCombatHUD::DrawCrosshair(const FVector2D& Center, float Scale)
{
	const FVector2D Directions[] = { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) };
	const float Gap = FMath::Max(0.0f, CenterGap) * Scale;
	const float Length = FMath::Max(1.0f, ArmLength) * Scale;
	const float Width = FMath::Max(1.0f, LineThickness * Scale);
	const float Border = FMath::Max(1.0f, Scale);
	const FLinearColor Outline(0.015f, 0.015f, 0.015f);
	for (const FVector2D& Direction : Directions)
	{
		const FVector2D Start = Center + Direction * Gap;
		const FVector2D End = Start + Direction * Length;
		const FVector2D OuterStart = Center + Direction * FMath::Max(0.0f, Gap - Border);
		const FVector2D OuterEnd = End + Direction * Border;
		DrawLine(OuterStart.X, OuterStart.Y, OuterEnd.X, OuterEnd.Y, Outline, Width + 2.0f * Border);
		DrawLine(Start.X, Start.Y, End.X, End.Y, CrosshairColor, Width);
	}
}

/** 当前本地控制器确认整发后调用。只把可见的唯一落点存进有界队列，末尾按整发优先级刷新一次 X。 */
void AGPCombatHUD::ShowShotImpacts(TConstArrayView<FGPShotImpact> Impacts, uint32 StaticSurfaceMask)
{
	if (Impacts.IsEmpty()) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	PruneImpacts(Now);

	EGPShotImpactType ShotMarker = EGPShotImpactType::Surface;
	int32 EffectsSpawned = 0;
	for (int32 Index = 0; Index < Impacts.Num(); ++Index)
	{
		const FGPShotImpact& Impact = Impacts[Index];
		const bool bSurface = Impact.Type == EGPShotImpactType::Surface;
		// 头部优先使用整发的原始类型，即使可见落点随后因弹片重合而合并。
		if (!bSurface && ShotMarker != EGPShotImpactType::EnemyHead) { ShotMarker = Impact.Type; }
		if (Impact.Point.ContainsNaN()) { continue; }

		const auto Earlier = Impacts.Left(Index);
		if (Earlier.ContainsByPredicate([&Impact, bSurface](const FGPShotImpact& Existing)
			{
				return bSurface == (Existing.Type == EGPShotImpactType::Surface)
					&& FVector::DistSquared(Existing.Point, Impact.Point) <= 1.0;
			}))
		{
			continue;
		}

		const bool bStaticSurface = (StaticSurfaceMask & (uint32(1) << Index)) != 0;
		if (EffectsSpawned < MaxEffectsPerShot && TrySpawnImpactFX(Impact, bStaticSurface))
		{
			++EffectsSpawned;
			continue;
		}
		if (ImpactFlashes.Num() == MaxFlashes) { ImpactFlashes.RemoveAt(0, EAllowShrinking::No); }
		ImpactFlashes.Add({ Impact, Now + (bSurface ? SurfaceFlashSeconds : EnemyFlashSeconds) });
	}

	// 打墙或打空不会刷新上一发的 X；本发有接触才会写入新颜色和结束时间。
	if (ShotMarker != EGPShotImpactType::Surface)
	{
		HitMarkerType = ShotMarker;
		HitMarkerEndsAt = Now + FMath::Max(0.01f, HitMarkerDuration);
	}
}

/** 仅为已去重的落点尝试可选资源。无有效方向、资源或空余预算时，调用方保留短闪。 */
bool AGPCombatHUD::TrySpawnImpactFX(const FGPShotImpact& Impact, bool bStaticSurface)
{
	if (!FApp::CanEverRender() || Impact.Normal.ContainsNaN()) { return false; }
	const FVector Normal = Impact.Normal.GetSafeNormal();
	if (Normal.IsNearlyZero()) { return false; }
	if (Impact.Type == EGPShotImpactType::Surface)
	{
		if (!bStaticSurface || !SurfaceDecalMaterial || SurfaceDecals.Num() >= MaxSurfaceDecals
			|| SurfaceDecalMaterial->GetMaterial()->MaterialDomain != MD_DeferredDecal)
		{
			return false;
		}
		const float Radius = FMath::Max(0.1f, DecalRadius);
		// Deferred Decal 的局部 X 是投影深度。+X 指向表面外侧，盒子向外偏 0.10 cm，
		// 仅让 0.05 cm 进入墙内。半径只铺开 Y/Z，避免弹孔随半径增大投到薄墙背面。
		UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(this, SurfaceDecalMaterial,
			FVector(0.15, Radius, Radius), Impact.Point + Normal * 0.10, Normal.Rotation(),
			FMath::Max(0.1f, DecalLifetime));
		if (!Decal) { return false; }
		SurfaceDecals.Add(Decal);
		return true;
	}

	if (!EnemyImpactFX || EnemyEffects.Num() >= MaxEnemyEffects) { return false; }
	// 资源约定局部 +X 向外，使用一次性系统的自动销毁。关闭池化以便 HUD 退出时只清理自己的组件。
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, EnemyImpactFX,
		Impact.Point, Normal.Rotation());
	if (!Effect) { return false; }
	EnemyEffects.Add(Effect);
	return true;
}

/** 开火和绘制入口用同一个游戏时钟清理。无画布时不需要额外 Tick 或每发的 Timer。 */
void AGPCombatHUD::PruneImpacts(double Now)
{
	ImpactFlashes.RemoveAll([Now](const FImpactFlash& Flash) { return Flash.EndsAt <= Now; });
	SurfaceDecals.RemoveAllSwap([](const TWeakObjectPtr<UDecalComponent>& Decal) { return !Decal.IsValid(); });
	EnemyEffects.RemoveAllSwap([](const TWeakObjectPtr<UNiagaraComponent>& Effect) { return !Effect.IsValid(); });
	if (HitMarkerEndsAt <= Now)
	{
		HitMarkerType = EGPShotImpactType::Surface;
		HitMarkerEndsAt = 0;
	}
}

/** 状态切换和 HUD 销毁时同步撤下本地提示。组件可能已因各自寿命销毁，只处理仍有效的弱引用。 */
void AGPCombatHUD::ClearShotImpacts()
{
	HitMarkerType = EGPShotImpactType::Surface;
	HitMarkerEndsAt = 0;
	ImpactFlashes.Reset();
	for (const TWeakObjectPtr<UDecalComponent>& Decal : SurfaceDecals)
	{
		if (UDecalComponent* Component = Decal.Get()) { Component->DestroyComponent(); }
	}
	SurfaceDecals.Reset();
	for (const TWeakObjectPtr<UNiagaraComponent>& Effect : EnemyEffects)
	{
		if (UNiagaraComponent* Component = Effect.Get()) { Component->DestroyComponent(); }
	}
	EnemyEffects.Reset();
}

void AGPCombatHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	ClearShotImpacts();
}

/** 绘制四条对角短臂，保留中心空隙。颜色由本发接触到的最高优先级部位决定。 */
void AGPCombatHUD::DrawHitMarker(const FVector2D& Center, float Scale)
{
	const FLinearColor Color = HitMarkerType == EGPShotImpactType::EnemyHead
		? FLinearColor(1.0f, 0.70f, 0.13f) : FLinearColor::White;
	const float Width = FMath::Max(1.0f, 2.0f * Scale);
	for (const FVector2D& Direction : { FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1) })
	{
		const FVector2D Start = Center + Direction * (6.0f * Scale);
		const FVector2D End = Center + Direction * (12.0f * Scale);
		DrawLine(Start.X, Start.Y, End.X, End.Y, Color, Width);
	}
}

/** 用当前画面的投影矩阵追踪短暂世界落点。投影返回 false 代表在镜头背面，不用射线做可见性检测。 */
void AGPCombatHUD::DrawImpactFlashes(const FIntRect& ViewRect, const FVector2D& CanvasOrigin, float Scale, double Now)
{
	const FMatrix ViewProjection = Canvas->SceneView->ViewMatrices.GetViewProjectionMatrix();
	for (const FImpactFlash& Flash : ImpactFlashes)
	{
		FVector2D Pixel;
		if (!FSceneView::ProjectWorldToScreen(Flash.Impact.Point, ViewRect, ViewProjection, Pixel)
			|| !IsInView(ViewRect, Pixel))
		{
			continue;
		}
		Pixel -= CanvasOrigin;
		if (Pixel.X < 0 || Pixel.Y < 0 || Pixel.X >= Canvas->ClipX || Pixel.Y >= Canvas->ClipY) { continue; }

		if (Flash.Impact.Type == EGPShotImpactType::Surface)
		{
			const float Opacity = (Flash.EndsAt - Now) / SurfaceFlashSeconds;
			DrawImpactDisc(*Canvas->Canvas, Pixel, 4.0f * Scale, FLinearColor(0.9f, 0.8f, 0.64f, Opacity));
			DrawImpactDisc(*Canvas->Canvas, Pixel, 2.7f * Scale, FLinearColor(0.027f, 0.021f, 0.018f, Opacity));
			continue;
		}

		const float Opacity = (Flash.EndsAt - Now) / EnemyFlashSeconds;
		const float Inner = (3.0f + 5.0f * (1.0f - Opacity)) * Scale;
		FCanvas& DrawCanvas = *Canvas->Canvas;
		FBatchedElements* Lines = DrawCanvas.GetBatchedElements(FCanvas::ET_Line);
		for (int32 Ray = 0; Ray < 6; ++Ray)
		{
			const float Angle = Ray * (UE_PI / 3.0f);
			const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
			const FVector2D Start = Pixel + Direction * Inner;
			const FVector2D End = Start + Direction * (6.0f * Scale);
			// AHUD::DrawLine 会丢弃透明度，火花单独使用支持 Alpha 的批量线绘制。
			Lines->AddTranslucentLine(FVector(Start, 0), FVector(End, 0), FLinearColor(1.0f, 0.32f, 0.05f, Opacity),
				DrawCanvas.GetHitProxyId(), FMath::Max(1.0f, 2.0f * Scale));
		}
	}
}
