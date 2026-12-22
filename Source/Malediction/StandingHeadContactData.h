#pragma once
// Generated source-alpha8 head envelope; alpha200 blood points. No fallback.
// Proof: ArtReview/VanecliftDodge/StandingContact-v1/standing-contact-proof.json
#include <cmath>
#include <cstring>
namespace Malediction {
struct StandingHeadContact {
 const char* BankKey;const char* Texture;unsigned Frame;
 float ActorHeight,RadiusX,RadiusY,FrontXFraction,CenterYFraction,WoundXFraction,WoundYFraction;
};
inline constexpr StandingHeadContact StandingHeadContacts[] = {
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,285.0f,15.0f,12.12f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,285.0f,30.0f,24.24f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,285.0f,15.0f,6.64907652f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,166.698113f,15.0f,12.12f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,166.698113f,30.0f,24.24f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"gait_vampire_head0_east_packed_v4","gait_vampire_head0_east_packed_v4",0,166.698113f,15.0f,6.64907652f,0.0775f,0.889722222f,0.0758333333f,0.893055556f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,285.0f,15.0f,12.12f,0.100985222f,0.912561576f,0.0972906404f,0.949507389f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,285.0f,30.0f,24.24f,0.100985222f,0.912561576f,0.0972906404f,0.949507389f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,285.0f,15.0f,6.64907652f,0.0960591133f,0.912561576f,0.092364532f,0.922413793f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,166.698113f,15.0f,12.12f,0.100985222f,0.912561576f,0.0972906404f,0.949507389f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,166.698113f,30.0f,24.24f,0.100985222f,0.912561576f,0.0972906404f,0.949507389f},
 {"vampire_head1_walk_east_atlas","vampire_head1_walk_east_atlas",0,166.698113f,15.0f,6.64907652f,0.100985222f,0.912561576f,0.0972906404f,0.949507389f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,285.0f,15.0f,12.12f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,285.0f,30.0f,24.24f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,285.0f,15.0f,6.64907652f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,166.698113f,15.0f,12.12f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,166.698113f,30.0f,24.24f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head2_walk_east_atlas","vampire_head2_walk_east_atlas",0,166.698113f,15.0f,6.64907652f,0.113065327f,0.912060302f,0.109296482f,0.918341709f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,285.0f,15.0f,12.12f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,285.0f,30.0f,24.24f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,285.0f,15.0f,6.64907652f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,166.698113f,15.0f,12.12f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,166.698113f,30.0f,24.24f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"vampire_head3_walk_east_atlas","vampire_head3_walk_east_atlas",0,166.698113f,15.0f,6.64907652f,0.100755668f,0.913098237f,0.09697733f,0.920654912f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,312.0f,15.0f,12.12f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,312.0f,30.0f,24.24f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,312.0f,15.0f,6.64907652f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,182.490566f,15.0f,12.12f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,182.490566f,30.0f,24.24f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head0_walk_east_atlas","werewolf_head0_walk_east_atlas",0,182.490566f,15.0f,6.64907652f,0.243654822f,0.856598985f,0.239847716f,0.856598985f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,312.0f,15.0f,12.12f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,312.0f,30.0f,24.24f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,312.0f,15.0f,6.64907652f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,182.490566f,15.0f,12.12f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,182.490566f,30.0f,24.24f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head1_walk_east_atlas","werewolf_head1_walk_east_atlas",0,182.490566f,15.0f,6.64907652f,0.258883249f,0.859137056f,0.252538071f,0.843908629f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,312.0f,15.0f,12.12f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,312.0f,30.0f,24.24f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,312.0f,15.0f,6.64907652f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,182.490566f,15.0f,12.12f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,182.490566f,30.0f,24.24f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head2_walk_east_atlas","werewolf_head2_walk_east_atlas",0,182.490566f,15.0f,6.64907652f,0.284263959f,0.847715736f,0.280456853f,0.828680203f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,312.0f,15.0f,12.12f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,312.0f,30.0f,24.24f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,312.0f,15.0f,6.64907652f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,182.490566f,15.0f,12.12f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,182.490566f,30.0f,24.24f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"werewolf_head3_walk_east_atlas","werewolf_head3_walk_east_atlas",0,182.490566f,15.0f,6.64907652f,0.265228426f,0.852791878f,0.258883249f,0.846446701f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,264.0f,15.0f,12.12f,0.129236083f,0.904652584f,0.127889874f,0.938307814f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,264.0f,30.0f,24.24f,0.129236083f,0.904652584f,0.127889874f,0.938307814f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,264.0f,15.0f,6.64907652f,0.129236083f,0.904652584f,0.114427782f,0.914076048f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,154.415094f,15.0f,12.12f,0.129236083f,0.904652584f,0.127889874f,0.938307814f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,154.415094f,30.0f,24.24f,0.129236083f,0.904652584f,0.127889874f,0.938307814f},
 {"necromancer_head0_walk_east_atlas","necromancer_head0_walk_east_atlas",0,154.415094f,15.0f,6.64907652f,0.129236083f,0.904652584f,0.127889874f,0.938307814f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,264.0f,15.0f,12.12f,0.139792864f,0.929754426f,0.135836462f,0.964043242f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,264.0f,30.0f,24.24f,0.139792864f,0.929754426f,0.135836462f,0.964043242f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,264.0f,15.0f,6.64907652f,0.139792864f,0.929754426f,0.133198861f,0.950855236f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,154.415094f,15.0f,12.12f,0.139792864f,0.929754426f,0.135836462f,0.964043242f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,154.415094f,30.0f,24.24f,0.147705668f,0.929754426f,0.143749266f,0.818975175f},
 {"necromancer_head1_walk_east_atlas","necromancer_head1_walk_east_atlas",0,154.415094f,15.0f,6.64907652f,0.139792864f,0.929754426f,0.135836462f,0.964043242f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,264.0f,15.0f,12.12f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,264.0f,30.0f,24.24f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,264.0f,15.0f,6.64907652f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,154.415094f,15.0f,12.12f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,154.415094f,30.0f,24.24f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head2_walk_east_atlas","necromancer_head2_walk_east_atlas",0,154.415094f,15.0f,6.64907652f,0.129470562f,0.930893344f,0.125586446f,0.949019223f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,264.0f,15.0f,12.12f,0.127362439f,0.937971292f,0.123382362f,0.959198365f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,264.0f,30.0f,24.24f,0.130015823f,0.937971292f,0.126035746f,0.842449463f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,264.0f,15.0f,6.64907652f,0.127362439f,0.937971292f,0.123382362f,0.959198365f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,154.415094f,15.0f,12.12f,0.127362439f,0.937971292f,0.123382362f,0.959198365f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,154.415094f,30.0f,24.24f,0.145936127f,0.937971292f,0.139302667f,0.829182542f},
 {"necromancer_head3_walk_east_atlas","necromancer_head3_walk_east_atlas",0,154.415094f,15.0f,6.64907652f,0.127362439f,0.937971292f,0.123382362f,0.959198365f},
};
inline const StandingHeadContact* FindStandingHeadContact(const char* bankKey,const char* texture,unsigned frame,
 float actorHeight,float radiusX,float radiusY,bool mirrored=false) {
 if(!bankKey||!texture||mirrored||!std::isfinite(actorHeight)||!std::isfinite(radiusX)||!std::isfinite(radiusY))return nullptr;
 for(const auto& row:StandingHeadContacts)if(row.Frame==frame&&std::strcmp(row.BankKey,bankKey)==0&&std::strcmp(row.Texture,texture)==0
  &&std::abs(row.ActorHeight-actorHeight)<.001f&&std::abs(row.RadiusX-radiusX)<.001f&&std::abs(row.RadiusY-radiusY)<.001f)return &row;
 return nullptr;
}
} // namespace Malediction
