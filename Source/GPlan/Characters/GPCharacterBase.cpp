// Copyright GPlan Project. All Rights Reserved.


#include "Characters/GPCharacterBase.h"

// Sets default values
AGPCharacterBase::AGPCharacterBase()
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

}

// Called when the game starts or when spawned
void AGPCharacterBase::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void AGPCharacterBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AGPCharacterBase::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

}

