// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

namespace GPGameplayTags
{
	//伤害传输（SetByCaller）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage)

	//技能标识与冷却
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Dodge)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Dodge)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_RadialBurst)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_RadialBurst)

	//战斗与生存状态
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging)
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_RadialBursting)
}
