// Copyright GPlan Project. All Rights Reserved.


#include "AbilitySystem/GPGameplayTags.h"

namespace GPGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "造成的伤害")

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Dodge, "Ability.Dodge", "闪避技能")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Dodge, "Cooldown.Dodge", "闪避冷却")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_RadialBurst, "Ability.RadialBurst", "360度环形弹幕技能")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_RadialBurst, "Cooldown.RadialBurst", "环形弹幕冷却")

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "已死亡状态")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invulnerable, "State.Invulnerable", "无敌状态（免疫伤害）")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dodging, "State.Dodging", "正在闪避")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_BlockWeaponFire, "State.BlockWeaponFire", "暂时禁止普通武器射击")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_BlockWeaponReload, "State.BlockWeaponReload", "暂时禁止换弹")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_RadialBursting, "State.RadialBursting", "正在释放环形弹幕")
}
