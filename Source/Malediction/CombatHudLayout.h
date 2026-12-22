#pragma once
// HUD only. Logical 1280x720 coordinates scale through the existing canvas.
namespace Malediction {
struct CombatHudRect {float X,Y,W,H;};
struct CombatHudLayout {
 static constexpr CombatHudRect Status{14,548,262,158};
 static constexpr CombatHudRect Commands{290,548,432,158};
 static constexpr CombatHudRect Detail{738,548,528,158};
 static constexpr CombatHudRect Description{754,588,496,42};
 static constexpr CombatHudRect Forecast{754,632,496,66};
 static constexpr CombatHudRect Caption{159,489,962,45};
 static constexpr CombatHudRect Turn{14,14,360,54};
 static constexpr CombatHudRect Dice{422,14,396,54};
 static constexpr CombatHudRect Reaction{436,398,408,76};
 static constexpr CombatHudRect Command(unsigned index) {return {302+(index%2)*212.f,586+(index/2)*36.f,200,32};}
 static constexpr float EnemyHealthHeight=28,EnemyHealthTextInset=3,EnemyHealthTextSize=14;
 static constexpr CombatHudRect EnemyHealth(float footX,bool boss) {const auto plate=Enemy(footX,boss);return {plate.X,plate.Y+31,plate.W,EnemyHealthHeight};}
 static constexpr CombatHudRect EnemyStatus(float footX,bool boss) {const auto hp=EnemyHealth(footX,boss);return {hp.X,hp.Y+hp.H+3,hp.W,24};}
 static constexpr CombatHudRect Enemy(float footX,bool boss) {return {boss?850.f:footX-104,boss?18.f:92.f,boss?396.f:208.f,28};}
};
} // namespace Malediction
