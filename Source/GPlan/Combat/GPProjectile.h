//Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GPProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UGameplayEffect;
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

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	//碰撞回调函数
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

private:
	bool bHasResolvedHit = false;
};
