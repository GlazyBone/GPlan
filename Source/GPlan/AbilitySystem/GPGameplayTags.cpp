// Copyright GPlan Project. All Rights Reserved.


#include "AbilitySystem/GPGameplayTags.h"

namespace GPGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "造成的伤害")

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Dodge, "Ability.Dodge", "闪避技能标签")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Dodge, "Cooldown.Dodge", "闪避冷却标签")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_RadialBurst, "Ability.RadialBurst", "360度环形弹幕技能标签")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_RadialBurst, "Cooldown.RadialBurst", "环形弹幕冷却标签")

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "已死亡状态标签")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invulnerable, "State.Invulnerable", "无敌状态标签（免疫伤害）")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dodging, "State.Dodging", "正在闪避")
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_RadialBursting, "State.RadialBursting", "正在释放环形弹幕")
}
