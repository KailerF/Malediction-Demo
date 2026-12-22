#pragma once
#include "CombatModel.h"

namespace Malediction {
struct CombatDialogueLine {const char* Speaker;const char* Text;const char* Cue;};
inline CombatDialogueLine EnemyCombatLine(EnemyKind Kind,bool Hurt,bool Opening,int Variation=0) {
    switch(Kind) {
    case EnemyKind::Guard:
        if(Hurt)return {"GAOLER","You little beast!","guard_combat_hurt"};
        if(Opening)return {"GAOLER","Back to your cell!","guard_combat_taunt"};
        return Variation%2?CombatDialogueLine{"GAOLER","On your knees. I will only ask once.",""}:CombatDialogueLine{"GAOLER","The keys stay with me.",""};
    case EnemyKind::Prisoner:
        return Hurt?CombatDialogueLine{"PRISONER","Stay away from me!","prisoner_combat_hurt"}:CombatDialogueLine{"PRISONER","I am not dying in here!","prisoner_combat_taunt"};
    case EnemyKind::Acolyte:return {"ACOLYTE","Your blood will open the way.","acolyte_combat_ritual"};
    case EnemyKind::Boss:
        if(Opening)return {"THE UNCHAINED","I will grind your bones to dust.","unbound_combat_taunt"};
        return Hurt?CombatDialogueLine{"THE UNCHAINED","They taught me pain. I remember.",""}:CombatDialogueLine{"THE UNCHAINED","No more chains. No more walls.",""};
    case EnemyKind::Infected:return Hurt?CombatDialogueLine{"INFECTED","It hurts... make it stop.",""}:CombatDialogueLine{"INFECTED","So cold. Give me your warmth.",""};
    case EnemyKind::Undead:return {"FAILED EXPERIMENT","A broken voice rasps beneath the restraints.",""};
    }
    return {"BLACKTHORN GAOL","The corridor falls silent.",""};
}
inline const char* PlayerCombatResponse(ClassId Class,bool Unarmed) {
    if(Unarmed)return Class==ClassId::Vampire?"You took the blade. You left the teeth.":Class==ClassId::Werewolf?"You cannot confiscate these claws.":"I have nothing left to lose.";
    return Class==ClassId::Vampire?"Your keys. Then your blood.":Class==ClassId::Werewolf?"I am done kneeling.":"Even here, the dead answer.";
}
}
