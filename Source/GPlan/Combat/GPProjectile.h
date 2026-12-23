//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "GPProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UGameplayEffect;
class AGPCampaignDirector;
class APawn;
UCLASS()
class GPLAN_API AGPProjectile : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	AGPProjectile();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bullet")
	TObjectPtr<USphereComponent> BulletCollision;//子弹的碰撞框

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bullet")
	TObjectPtr<UStaticMeshComponent> BulletMesh;//子弹的模型组件

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bullet")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;//子弹移动组件

	UPROPERTY(EditDefaultsOnly, Category = "Bullet")
	float Damage = 20.0f;//默认子弹伤害

	/** 命中时由来源 ASC 应用到目标 ASC 的即时伤害效果。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bullet|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** 初始化子弹的伤害 */
	void InitProjectile(float InDamage);

	/** 延迟生成并在 BeginPlay 前设置伤害。生成失败或立即销毁时返回空。 */
	static AGPProjectile* SpawnProjectile(UWorld* World, TSubclassOf<AGPProjectile> ProjectileClass,
		FVector Location, FVector Direction, float InDamage, AActor* Owner, APawn* Instigator);
	/** 用发射时的战役归属识别旧弹丸，即使来源敌人和波次已被回收。 */
	bool BelongsToCampaign(const AGPCampaignDirector& Campaign) const;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	//碰撞回调函数
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

private:
	/** 敌人回收后，在途弹丸仍可使用发射时的伤害上下文。 */
	UPROPERTY()
	FGameplayEffectSpecHandle CachedEnemySourceSpec;

	TWeakObjectPtr<AGPCampaignDirector> CampaignOwner;
	bool bHasResolvedHit = false;
};
