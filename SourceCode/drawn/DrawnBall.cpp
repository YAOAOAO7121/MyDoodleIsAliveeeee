#include "DrawnBall.h"
#include "../enemy/Enemy.h"
#include "../level/Level.h"
#include "../data/DataCenter.h"
#include "../doodle/Doodle.h"
#include "../doodle/Sketch.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro.h>

namespace {
	// 三種球的數值表：用「表」而不是三個子類別，因為三種球的行為步驟完全一樣，只是數字不同
	// （跟 InkBullet 的 SPECS、Player 的 SHOT_STYLES 同一個做法）
	struct Spec {
		double launch_vx;   // 丟出去的水平速度
		double launch_vy;   // 丟出去時往上的速度
		double gravity;
		double bounce;      // 反彈後保留多少速度（1 = 完全彈性，0 = 完全不彈）
		double friction;    // 每幀水平速度保留多少
		int life;           // 幾幀後自己消失
		int damage;
		int hits;           // 最多打幾隻
		const char *name;   // 畫好時跳出來的字；nullptr = 用辨識器原本的 BALL
	};
	const Spec SPECS[] = {
		/* MARBLE  */ { 9.0, -6.0, 0.5,  0.80, 0.990, 240, 1,  3, "MARBLE"  },
		/* NORMAL  */ { 6.0, -7.0, 0.5,  0.65, 0.985, 240, 2,  1, nullptr   },
		/* BOWLING */ { 4.5, -3.0, 0.6,  0.25, 0.996, 360, 3, 99, "BOWLING" },
	};
	constexpr double MARBLE_MAX_R  = 22;   // 半徑 < 22（直徑不到 44 px）= 彈珠
	constexpr double BOWLING_MIN_R = 45;   // 半徑 ≥ 45（直徑 90 px 以上，比主角還大）= 保齡球
	constexpr double MARBLE_KICK_VY = -5;  // 彈珠打中敵人後往上彈的速度

	const Spec &spec_of(DrawnBall::Kind k) { return SPECS[static_cast<int>(k)]; }
}

DrawnBall::Kind DrawnBall::kind_for(double r) {
	if(r < MARBLE_MAX_R)   return Kind::MARBLE;
	if(r >= BOWLING_MIN_R) return Kind::BOWLING;
	return Kind::NORMAL;
}

const char *DrawnBall::label() const {
	return spec_of(kind).name;
}

DrawnBall::DrawnBall(const std::vector<Point> &stroke, double player_center_x) : DrawnObject(stroke) {
	cx0 = (left + right) / 2;
	cy0 = (top + bottom) / 2;
	radius = std::max(right - left, bottom - top) / 2;
	kind = kind_for(radius);
	const Spec &sp = spec_of(kind);
	// 畫在主角右邊就往右丟，畫在左邊就往左丟
	const int dir = (cx0 >= player_center_x) ? 1 : -1;
	vx = sp.launch_vx * dir;
	vy = sp.launch_vy;
	life = sp.life;
	hits_left = sp.hits;
}

void DrawnBall::update() {
	const Spec &sp = spec_of(kind);
	vy += sp.gravity;
	vx *= sp.friction;
	dx += vx;
	hit_terrain_side();   // 12/21：撞到牆會彈回來、撞碎草稿牆、按下開關
	dy += vy;

	// 反彈：往下掉、這一幀球底穿過某塊地形的上緣（地面、方塊頂、平台都算）就彈起來
	// 坑裡沒有地形，所以球滾到坑就會掉下去
	if(vy > 0) {
		const double cx = cx0 + dx;
		const double bottom = cy0 + dy + radius;
		const double prev_bottom = bottom - vy;
		for(auto &t : DataCenter::get_instance()->terrain) {
			if(t->is_removed() || !t->is_floor()) continue;   // 碎掉的牆、禁畫區、開關都不是地板
			if(cx < t->get_left() || cx > t->get_right()) continue;
			if(prev_bottom <= t->get_top() + 0.5 && bottom >= t->get_top()) {
				dy = t->get_top() - radius - cy0;
				vy = -vy * sp.bounce;
				if(std::fabs(vy) < 1.5) vy = 0;   // 彈得太小就停在上面滾，不要一直抖
				break;
			}
		}
	}

	angle += vx / radius;                 // 跟 BALL 型主角一樣：滾動角度 = 距離 ÷ 半徑
	shape->update_center_x(cx0 + dx);
	shape->update_center_y(cy0 + dy);

	if(--life <= 0) alive = false;
}

void DrawnBall::hit_terrain_side() {
	// 球的「側面碰撞框」：上下各縮掉 40%，滾在地上、擦過平台邊緣都不算撞到，只有真的撞上牆才算
	const double cx = cx0 + dx, cy = cy0 + dy, hh = radius * 0.6;
	const double pcx = cx - vx;   // 這一幀移動之前的位置
	const Terrain::Impact what = (kind == Kind::BOWLING) ? Terrain::Impact::BOWLING : Terrain::Impact::BALL;
	for(auto &t : DataCenter::get_instance()->terrain) {
		if(t->is_removed() || !t->overlaps(cx - radius, cy - hh, cx + radius, cy + hh)) continue;
		const bool broke = t->on_impact(what);   // 草稿牆被保齡球撞碎 → true；開關被撞到 → 按下去（回傳 false）
		if(broke || t->is_removed() || !t->is_solid()) continue;
		// 移動之前就已經卡在牆裡（畫的時候圈到牆裡面了）：不要彈，讓它自己滾出來，不然會一直原地抖
		if(t->overlaps(pcx - radius, cy - hh, pcx + radius, cy + hh)) continue;
		dx -= vx;            // 退回撞到之前
		vx = -vx * 0.6;      // 反彈，掉一些速度
		Sfx::play_at(Sfx::Id::BALL_KICK, cx, 1.2f);
		break;
	}
}

void DrawnBall::on_enemy(Enemy &e) {
	if(!alive || !e.is_alive() || !e.shape->overlap(*shape)) return;
	if(std::find(hit_ids.begin(), hit_ids.end(), e.get_id()) != hit_ids.end()) return;   // 這隻打過了
	e.hurt_by(spec_of(kind).damage, Enemy::Hit::DRAWN);   // 畫的東西：Boss 的護盾擋不住
	hit_ids.push_back(e.get_id());
	if(--hits_left <= 0) { alive = false; return; }   // 普通球：打一隻就消失
	if(kind == Kind::MARBLE) {
		// 彈珠：撞到就反彈回來、往上跳一下，有機會再撞到下一隻
		vx = -vx * 0.8;
		vy = MARBLE_KICK_VY;
	}
	// 保齡球：什麼都不改，直接繼續往前滾（穿透）
}

void DrawnBall::draw() {
	// 旋轉 + 平移：以原本的中心為軸轉 angle，再移到目前位置
	ALLEGRO_TRANSFORM t, saved;
	al_copy_transform(&saved, al_get_current_transform());
	al_identity_transform(&t);
	al_translate_transform(&t, -cx0, -cy0);            // ① 中心移到原點
	al_rotate_transform(&t, angle);                    // ② 繞原點旋轉
	al_translate_transform(&t, cx0 + dx, cy0 + dy);    // ③ 移到目前位置
	al_compose_transform(&t, &saved);                  // ④ 套上鏡頭
	al_use_transform(&t);
	Doodle::draw_strokes({ stroke }, 0, 0, Sketch::seed());
	al_use_transform(&saved);                          // ⑤ 還原
}