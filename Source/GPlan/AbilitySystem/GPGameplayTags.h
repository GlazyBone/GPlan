// Copyright GPlan Project. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

namespace GPGameplayTags
{
	//造成的伤害
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage)
	//闪避技能
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Dodge)
	//闪避冷却
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Dodge)
	//360度环形弹幕技能
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_RadialBurst)
	//环形弹幕冷却
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_RadialBurst)
	//已死亡状态
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead)
	//无敌状态（免疫伤害）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable)
	//正在闪避
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging)
	//拥有此标签期间普通武器停火，允许多个来源叠加
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_BlockWeaponFire)
	// 禁止换弹，可与禁射独立叠加
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_BlockWeaponReload)
	//正在释放环形弹幕
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_RadialBursting)
}
