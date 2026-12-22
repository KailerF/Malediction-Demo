#pragma once
#include <vector>
#include <algorithm>
#include <cstring>

namespace Malediction {
// Painted chapters share one timeline/input contract. No world actors are
// composed into these illustrations; captions and audio use the same script.
struct StoryBeat {
    const char* Id;
    const char* Title;
    const char* Speaker;
    const char* Text;
    const char* Texture;
    int Panel;
    const char* Voice;
    const char* Effect;
    float VoiceLead = 0;
    bool SequencedPaintings = false;
    float EffectLead = 0;
    float EffectGain = .55f;
};
// Change complete paintings at deliberate story moments; never animate a
// cut-out actor over the scene. Fractions include the final reading hold.
inline int StoryPaintingPanel(const StoryBeat& beat,float elapsed,float duration) {
    if(!beat.SequencedPaintings||duration<=0)return beat.Panel;
    const float t=std::clamp(elapsed/duration,0.f,1.f);
    return t<.22f?0:t<.55f?1:t<.80f?2:3;
}
inline const char* StoryPaintingEffect(const StoryBeat& beat,int panel) {
    if(!beat.SequencedPaintings)return "";
    return panel==2?"chain_break":panel==3?"wall_collapse":"";
}
inline std::vector<StoryBeat> StoryChapter(int chapter) {
    switch(chapter) {
    case 0:return {
        {"origin_war","CALDONIA / BEFORE THE ISLAND","YOU","The war took my parents before I was old enough to understand it. Caldonia gave me a uniform, a rifle, and an order to survive. I was still a boy. They called me a soldier.","story_origin_v1",0,"story_origin_war",""},
        {"origin_sale","THE PRICE OF A SOLDIER","YOU","My commanding officer promised to send me home. Instead, he signed me over to Doctor Erasmus Vane. The doctor owned an island. My officer owned a debt. I was how he paid it.","story_origin_v1",1,"story_origin_sale",""},
        {"origin_island","VANECLIFT / THE DESCENT","YOU","Vaneclift rose out of the sea like a broken tooth. They marched us down through the rock. Blackthorn Gaol lay beneath the island, beyond the reach of daylight. No charges. No trial. Doctor Vane was waiting for ten boys nobody would come looking for.","story_origin_v1",2,"story_origin_island","prison_ambience"},
        {"origin_ward","TEN BEDS / TWO SURVIVORS","YOU","I remember ten beds. The screaming behind the screens. Then eight beds fell silent. Only two of us survived what Vane did. Years passed. Our bodies changed. Something inside us woke. The other survivor was kept below.","story_origin_v1",3,"story_origin_ward","experiment_distress",4.4f,false,.35f,.62f},
        {"chains","THE DEEP WARD","YOU","Far below our cells, iron gave way. They had kept him chained in darkness for years. His eyes opened. He tore free, broke through the ward wall, and fell upon the men outside. Two locked passages away, our guards heard nothing.","story_chains_v1",0,"story_chains","",0,true},
        {"cards","CELLBLOCK / THE LAST QUIET HAND","GAOLER HOBB","Three kings. Pay up, Rusk. And pass the rum.","story_guards_v2",1,"guard_cards","card_shuffle"},
        {"laughter","THE LAST QUIET HAND","THE GUARDS","[Laughter over the cards.]","story_guards_v2",1,"guards_laugh","card_slap"},
        {"rum","CELLBLOCK / THE LAST QUIET HAND","GAOLER RUSK","One more hand, Hobb. This bottle is not empty yet.","story_guards_v2",1,"guard_rum","rum_pour"},
        {"taunt","CELLBLOCK / THE LAST QUIET HAND","GAOLER HOBB","Quiet in those cells! Rattle all you like. You are not getting out.","story_guards_v2",1,"guard_taunt","rum_drink"},
        {"breach","THE CELLBLOCK WALL GIVES WAY","YOU","The rum was still at Hobb's lips when the wall burst in. Stone buried the cards. The guards never reached their weapons. He hurled Rusk against my bars, then dragged the others into the dark. The key stayed in Rusk's hand.","story_guards_v2",2,"story_breach","wall_collapse",1.65f},
        {"key","A HAND'S REACH","YOU","Rusk's hand lay just beyond the bars. In it, the key. My lock still held. I could reach him. I could get out.","story_guards_v2",3,"story_key","key_jingle"}
    };
    case 1:return {{"passage","COLD PASSAGE / RECEIVING WING","YOU","The receiving passage. They brought us down here with sacks over our heads. Salt seeped through the mortar. Somewhere above all that stone lay the sea. Blackthorn was a prison before Vane made it a laboratory.","story_rooms_v1",0,"story_room_passage","door_open"}};
    case 2:return {{"infirmary","THE INFIRMARY AND VIGIL","YOU","Clean sheets on one side. A prayer desk on the other. They called this mercy. The records never used our names, only numbers. Somewhere in these pages was the proof of what Vane had done.","story_rooms_v1",1,"story_room_infirmary","door_open"}};
    case 3:return {{"armory","THE ARMORY","YOU","The armory smelled of oil and wet leather. Batons for the guards. Bows for the watch. I could take something that would keep me alive, or trust what the experiments had left inside me.","story_rooms_v1",2,"story_room_armory","door_open"}};
    case 4:return {{"riot","THE RIOT GALLERY","YOU","Here the prison turned on itself. Guards held their line. Prisoners fought to break it. Neither side was mine. Every fight would cost me. Every fight I survived might prepare me for him.","story_rooms_v1",3,"story_room_riot","enemy_sword"}};
    case 5:return {
        {"recognition","THE UNCHAINED","YOU","At the end of the ward, he stopped. Beneath the scars, beneath everything Vane had made of him, I knew those eyes. The boy from the other bed.","story_boss_v1",0,"story_boss_memory",""},
        {"remember","THE UNCHAINED","THE UNCHAINED","I... remember you.","story_boss_v1",0,"story_boss_remember","boss_grunt"},
        {"rage","THE UNCHAINED","YOU","He tried to say more. The words broke in his throat. Then the rage came back. His hand closed around a piece of fallen stone.","story_boss_v1",1,"story_boss_rage","monster_roar"}
    };
    case 6:return {{"collapse","THROUGH THE WALL / LOWER WARD","YOU","He caught me before I could turn. The wall vanished beneath my back. We fell into the lower ward, where it had all begun. He was still coming. I had to get up.","story_boss_v1",2,"story_boss_collapse","wall_collapse",1.65f}};
    case 7:return {{"escape","VANECLIFT / DAWN","YOU","Beyond the last gate, a stair cut through the rock. I climbed until I could taste the sea. Then daylight. I had escaped Blackthorn, but Vaneclift was still his island. I carried the truth with me. And the voice of the only other boy who survived.","story_boss_v1",3,"story_escape","door_open"}};
    default:return {};
    }
}
}
