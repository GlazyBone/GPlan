# GPlan

[简体中文](README.md) · **English**

**A sci-fi shooter built with Unreal Engine 5.5 and C++.**

A routine mission to clear out a handful of robots leads a cybernetically enhanced mercenary deep into a research facility. Each camera perspective serves a different purpose. Aim precisely in first person, peek around corners in third person, and switch to a top-down view to find a way out when enemies surround you.

> **Source code preview.** This repository omits maps, Blueprints, models, animations, and UI assets. The complete game cannot run from this checkout. A download link will be posted here when a standalone demo is available.

## Development status

- **Playtested in the editor** — Switch between three perspectives on the same character, fire weapons, unleash a radial burst, and dodge enemies that detect, pursue, and shoot at the player. The standalone wave map supports victory, defeat, and restart.
- **Covered by automated tests** — Combat areas activate in sequence and can contain multiple waves. The two-area scenario passes automated tests. Work on the playable campaign map is ongoing.
- **Planned** — Checkpoints, story-driven unlocks, weapon pickups, attachments, inventory, and a boss encounter. The first playable release will focus on single-player, followed by co-op for up to four players.

## Code guide

| Question | Implementation | Source |
|---|---|---|
| How do three perspectives share a weapon? | The character supplies the aim point. The weapon calculates the shot from the muzzle. Top-down aiming keeps shots horizontal and prevents firing backward when the cursor is close to the character. | [Character and camera](Source/GPlan/Characters/GPPlayerCharacter.cpp) · [Weapon](Source/GPlan/Combat/GPWeaponBase.cpp) |
| How is damage applied? | On impact, a projectile passes `Data.Damage` through SetByCaller. The Gameplay Ability System (GAS) resolves attribute changes. | [Projectile](Source/GPlan/Combat/GPProjectile.cpp) · [Attribute set](Source/GPlan/AbilitySystem/GPAttributeSet.cpp) |
| How do abilities affect combat? | The dodge uses root motion and a speed curve. The radial burst fires projectiles around the character. Each ability has its own cooldown. | [Dodge](Source/GPlan/AbilitySystem/GPGA_Dodge.cpp) · [Radial burst](Source/GPlan/AbilitySystem/GPGA_RadialBurst.cpp) |
| When does an enemy fire? | The AI controller updates the blackboard from perception events. A behavior tree task initiates a shot after the firing logic checks the target and line of sight. | [AI controller](Source/GPlan/AI/GPEnemyAIController.cpp) · [Firing task](Source/GPlan/AI/GPBTTask_FireAtTarget.cpp) |
| What happens when an area is clear? | The campaign director listens for entry into the next area. The wave director schedules spawns and tracks live enemies. The game mode counts valid kills and decides when the match ends. | [Campaign](Source/GPlan/Framework/GPCampaignDirector.cpp) · [Waves](Source/GPlan/Framework/GPWaveDirector.cpp) · [Game mode](Source/GPlan/Framework/GPGameMode.cpp) |

## A test case to follow

The [two-area automation test](Source/GPlan/Tests/GPCampaignTest.cpp) checks how the campaign handles an early visit to Area B. No enemies spawn there until the player defeats both enemies in Area A and enters B again. The fifth kill would end a match under the original rules. In the campaign, victory must wait until the sixth and final enemy dies.

See the [C++ test suite](Source/GPlan/Tests) for more cases. Builds, automated tests, and editor playtests use the full local project with its assets.
