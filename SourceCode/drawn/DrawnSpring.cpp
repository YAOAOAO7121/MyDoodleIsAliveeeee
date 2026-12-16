#include "DrawnSpring.h"
#include "../player/Player.h"
#include "../enemy/Enemy.h"
#include "../shapes/Rectangle.h"
#include "../doodle/Doodle.h"
#include "../doodle/Sketch.h"
#include "../audio/Sfx.h"
#include <allegro5/allegro.h>

namespace {
	constexpr double BOUNCE_SPEED  = 19.0;   // 彈起來的速度（一般跳躍是 11～15）
	constexpr int    SQUASH_FRAMES = 10;
	constexpr double ENEMY_LAUNCH_VY = -16.0;   // 敵人被彈多高（約 210 px）
	constexpr double ENEMY_LAUNCH_VX = 3.0;     // 往旁邊飛多快：飛大約 50 幀 → 橫移 150 px，夠飛過一個坑
	// 判斷範圍左右各多 14 px：橡皮擦怪伸手 12 px 就能擦東西，範圍不夠大的話它會站在外面把彈簧擦掉，永遠不會被彈
	constexpr double ENEMY_REACH = 14.0;
}

void DrawnSpring::update() {
	if(squash > 0) --squash;
}

void DrawnSpring::on_player(Player &p) {
	// 跟平台同一套「從上面掉下來」的判斷，表面是彈簧的頂端
	const bool falling   = p.get_vy() > 0;
	const bool was_above = p.prev_bottom() <= top;
	const bool now_below = p.bottom() >= top;
	const bool overlap_x = p.right() > left && p.left() < right;
	if(falling && was_above && now_below && overlap_x) {
		p.land_on(top);              // 先站上去，位置才正確
		p.bounce(BOUNCE_SPEED);      // 再彈起來
		squash = SQUASH_FRAMES;
		Sfx::play(Sfx::Id::SPRING);
	}
}

void DrawnSpring::on_enemy(Enemy &e) {
	if(!e.can_launch() || e.is_airborne()) return;   // 會飛的、Boss、已經在空中的：不理
	const Rectangle area(left - ENEMY_REACH, top - 4, right + ENEMY_REACH, bottom + 4);
	if(!area.overlap(*e.shape)) return;
	// 順著走過來的方向飛「越過」彈簧：從左邊走過來的往右飛。
	// 為什麼不是彈回去？敵人走到坑邊本來就會回頭；把彈簧畫在坑邊，就是要把牠往坑的那一邊送
	const double dir = (e.shape->center_x() < (left + right) / 2) ? 1 : -1;
	e.launch(dir * ENEMY_LAUNCH_VX, ENEMY_LAUNCH_VY);
	squash = SQUASH_FRAMES;
	Sfx::play_at(Sfx::Id::SPRING, (left + right) / 2, 0.9f);   // 彈敵人：稍微低一點，聽得出不是自己被彈
}

void DrawnSpring::draw() {
	// 壓扁：以彈簧底部為軸心，把高度縮小。用 transform 做，不用改那一筆的點
	const float k = 1.0f - 0.5f * squash / SQUASH_FRAMES;   // 1 = 原狀，0.5 = 壓到一半
	ALLEGRO_TRANSFORM t, saved;
	al_copy_transform(&saved, al_get_current_transform());  // 記住目前的變換（裡面有鏡頭位移）
	al_identity_transform(&t);
	al_translate_transform(&t, 0, -bottom);   // ① 把底部移到 y = 0
	al_scale_transform(&t, 1, k);             // ② 以 y = 0 為軸縮放高度
	al_translate_transform(&t, 0, bottom);    // ③ 移回原位
	al_compose_transform(&t, &saved);         // ④ 再套上原本的鏡頭變換
	al_use_transform(&t);
	Doodle::draw_strokes({ stroke }, 0, 0, Sketch::seed());
	al_use_transform(&saved);                 // ⑤ 一定要還原，否則之後畫的東西全部被壓扁
}