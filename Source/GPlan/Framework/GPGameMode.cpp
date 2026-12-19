//Copyright GPlan Project. All Rights Reserved.

#include "Framework/GPGameMode.h"
#include "GPlan.h"
#include "Framework/GPPlayerState.h"
#include "GameFramework/PlayerController.h"


AGPGameMode::AGPGameMode()
{
	PlayerStateClass = AGPPlayerState::StaticClass();
}

void AGPGameMode::NotifyEnemyKilled(AActor* EnemyActor)
{
	if (!HasAuthority() || bMatchEnded || !IsValid(EnemyActor)) { return; }
    ++EnemiesKilled;

    UE_LOG(LogGP, Display, TEXT("Enemy killed: %s | Total Kills: %d"), *GetNameSafe(EnemyActor), EnemiesKilled);

    if (KillsToWin > 0 && EnemiesKilled >= KillsToWin)
    {
		FinishMatch(true);
    }
}

void AGPGameMode::NotifyPlayerDied(APawn* PlayerPawn)
{
	if (!HasAuthority() || bMatchEnded || !IsValid(PlayerPawn)) { return; }
	APlayerController* PlayerController = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PlayerController || PlayerController->GetPawn() != PlayerPawn) { return; }
	FinishMatch(false);
}

void AGPGameMode::FinishMatch(bool bWon)
{
	if (!HasAuthority() || bMatchEnded) { return; }
	bMatchEnded = true;
	bGameWon = bWon;
	UE_LOG(LogGP, Display, TEXT("Match ended: %s | Final Kills: %d"), bWon ? TEXT("Victory") : TEXT("Defeat"), EnemiesKilled);
	if (bWon)
	{
		UE_LOG(LogGP, Display, TEXT("Level Cleared!"));
		OnGameWon.Broadcast();
	}
	OnMatchEnded.Broadcast(bGameWon, EnemiesKilled);
}

void AGPGameMode::GetMatchResult(bool& bOutWon, int32& OutFinalKills) const
{
	bOutWon = bGameWon;
	OutFinalKills = EnemiesKilled;
}
