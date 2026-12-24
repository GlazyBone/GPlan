// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/GPShotImpact.h"
#include "GameFramework/HUD.h"
#include "GPCombatHUD.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class UDecalComponent;
class UNiagaraComponent;

/**
 * 武器测试图的本地射击反馈。沿用玩家自己的 HUD 画布，与现有弹药和技能 UMG 共存。
 * 由测试 GameMode 选择此类或蓝图子类，其他地图不必替换 HUD。
 */
UCLASS(Blueprintable)
class GPLAN_API AGPCombatHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	/** 整发最多 32 个落点。掩码的对应位表示该表面允许放置贴花。 */
	void ShowShotImpacts(TConstArrayView<FGPShotImpact> Impacts, uint32 StaticSurfaceMask);
	void ClearShotImpacts();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 十字准星各臂颜色。绘制时加深色描边，使浅色墙面和暗处都能辨认。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair")
	FLinearColor CrosshairColor = FLinearColor::White;

	/** 每条准星臂的长度，单位为 1080p 画布上的像素。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "1.0"))
	float ArmLength = 6.0f;

	/** 从准星中心到每条臂内端的距离。中间留空，避免遮住远处的头部。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "0.0"))
	float CenterGap = 4.0f;

	/** 准星臂的线宽，单位为 1080p 画布上的像素。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "1.0"))
	float LineThickness = 2.0f;

	/** 击中敌人时准星旁的交叉标记保留时间，单位秒。重复命中时刷新。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.01", Units = "s"))
	float HitMarkerDuration = 0.16f;

	/** 可选的墙面弹孔材质，材质域为 Deferred Decal。未配置时仍提供短暂落点提示。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Impact")
	TObjectPtr<UMaterialInterface> SurfaceDecalMaterial;

	/** 弹孔投影在墙面上的半径，单位 cm。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.1", Units = "cm"))
	float DecalRadius = 3.0f;

	/** 弹孔自动消失时间，单位秒，避免连射后长期堆积。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.1", Units = "s"))
	float DecalLifetime = 6.0f;

	/** 可选的机器人受击火花，选择只播放一次的 Niagara 系统。未配置时由画布提供短闪。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Impact")
	TObjectPtr<UNiagaraSystem> EnemyImpactFX;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FGPCombatHUDLayoutTest;
	friend class FGPCombatHUDHitscanTest;
	friend class FGPWeaponPelletTargetsTest;
	friend class FGPRecoilLifecycleTest;
	friend class FGPRecoilCameraModesTest;
	friend class FGPWeaponHitscanCheckpointTest;
#endif
	struct FImpactFlash
	{
		FGPShotImpact Impact;
		double EndsAt = 0;
	};

	static TOptional<FVector2D> ResolveMarkerAnchor(const FIntRect& ViewRect, const FVector2D& CanvasOrigin,
		bool bTopDown, const TOptional<FVector2D>& MousePosition);
	void DrawCrosshair(const FVector2D& Center, float Scale);
	void DrawHitMarker(const FVector2D& Center, float Scale);
	void DrawImpactFlashes(const FIntRect& ViewRect, const FVector2D& CanvasOrigin, float Scale, double Now);
	void PruneImpacts(double Now);
	bool TrySpawnImpactFX(const FGPShotImpact& Impact, bool bStaticSurface);

	TArray<FImpactFlash> ImpactFlashes;
	TArray<TWeakObjectPtr<UDecalComponent>> SurfaceDecals;
	TArray<TWeakObjectPtr<UNiagaraComponent>> EnemyEffects;
	double HitMarkerEndsAt = 0;
	EGPShotImpactType HitMarkerType = EGPShotImpactType::Surface;
};
