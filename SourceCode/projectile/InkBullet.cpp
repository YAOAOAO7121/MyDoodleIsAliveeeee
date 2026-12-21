#include "InkBullet.h"
#include "../data/DataCenter.h"
#include "../shapes/Circle.h"
#include "../terrain/Terrain.h"
#include "../enemy/Enemy.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	// 每種子彈的數值：速度、半徑、可以穿過幾隻、射程（幾幀）
	struct ShotSpec { double speed, radius; int pierce, life; };
	const ShotSpec SPECS[] = {
		// speed radius pierce life
		{ 10.0, 6.0, 0, 600 },   // NORMAL
		{ 16.0, 5.0, 2, 600 },   // LANCE：最多打中 3 隻（穿過 2 隻）
		{  9.0, 5.0, 0,  36 },   // SPREAD：飛 36 幀 ≈ 320 px 就散掉
		{  9.0, 8.0, 0, 240 },   // BOUNCE：4 秒後消失
		{  7.0, 6.0, 0, 240 },   // HOMING
	};
	const ShotSpec &spec(ShotKind k) { return SPECS[static_cast<int>(k)]; }

	constexpr double BOUNCE_GRAVITY = 0.35;   // 彈跳球的重力
	constexpr double BOUNCE_KEEP    = 0.75;   // 每彈一次，速度剩幾成
	constexpr int    BOUNCE_TIMES   = 3;
	constexpr double HOMING_RANGE   = 260;    // 追蹤：只追這個距離內的敵人（12/16：400 → 260，離太遠要先瞄一下）
	constexpr double HOMING_TURN    = 0.055;  // 每幀最多轉幾弧度（12/16：0.08 → 0.055，目標移動快的時候會追丟）
	constexpr double PI = 3.14159265358979323846;   // 不用 M_PI：-std=c++17 嚴格模式下 MinGW 不一定有定義
}

InkBullet::InkBullet(double x, double y, double dir_x, double dir_y, int damage, ShotKind kind)
	: kind(kind), x(x), y(y), vx(dir_x * spec(kind).speed), vy(dir_y * spec(kind).speed),
	  radius(spec(kind).radius), damage(damage), pierce_left(spec(kind).pierce), life(spec(kind).life) {
	if(kind == ShotKind::BOUNCE) bounces_left = BOUNCE_TIMES;
	shape = std::make_unique<Circle>(x, y, radius);
}

bool InkBullet::can_hit(int enemy_id) const {
	return std::find(hit_ids.begin(), hit_ids.end(), enemy_id) == hit_ids.end();
}

void InkBullet::on_hit(int enemy_id) {
	hit_ids.push_back(enemy_id);
	if(--pierce_left < 0) alive = false;   // 穿透次數用完
}

void InkBullet::update() {
	++frame;
	const double px = x, py = y;
	switch(kind) {
		case ShotKind::BOUNCE:
			vy += BOUNCE_GRAVITY;
			break;
		case ShotKind::HOMING:
			steer_to_enemy();
			break;
		default:
			break;
	}
	x += vx;
	y += vy;
	if(kind == ShotKind::BOUNCE) bounce_on_terrain(px, py);
	shape->update_center_x(x);
	shape->update_center_y(y);

	// 射程用完、或飛出「目前看得到的範圍」就標記死亡；真正從清單移除交給 OperationCenter
	DataCenter *DC = DataCenter::get_instance();
	if(--life <= 0) alive = false;
	if(x < DC->camera_x - radius || x > DC->camera_x + DC->view_w() + radius ||
	   y < DC->camera_y - 200 || y > DC->camera_y + DC->view_h() + radius)   // 上面多留一點：彈跳球會往上拋
		alive = false;
}

void InkBullet::steer_to_enemy() {
	DataCenter *DC = DataCenter::get_instance();
	// 找最近、還活著、還沒打過的敵人
	const Enemy *target = nullptr;
	double best = HOMING_RANGE * HOMING_RANGE;
	for(auto &e : DC->enemies) {
		if(!e->is_alive() || !can_hit(e->get_id())) continue;
		const double dx = e->shape->center_x() - x, dy = e->shape->center_y() - y;
		if(dx * dx + dy * dy < best) { best = dx * dx + dy * dy; target = e.get(); }
	}
	if(!target) return;   // 附近沒有敵人：照原方向直飛
	// 轉向：算出「現在的角度」和「指向敵人的角度」差多少，每幀最多轉 HOMING_TURN
	const double now = std::atan2(vy, vx);
	const double want = std::atan2(target->shape->center_y() - y, target->shape->center_x() - x);
	double diff = want - now;
	while(diff > PI) diff -= 2 * PI;    // 把角度差換到 -π ~ π，才會往「比較近的那一邊」轉
	while(diff < -PI) diff += 2 * PI;
	const double a = now + std::max(-HOMING_TURN, std::min(diff, HOMING_TURN));
	const double speed = spec(kind).speed;
	vx = std::cos(a) * speed;
	vy = std::sin(a) * speed;
}

void InkBullet::bounce_on_terrain(double prev_x, double prev_y) {
	// 1. 撞到實心地形的側面：退回去、左右反彈
	if(Terrain::any_solid(x - radius, prev_y - radius, x + radius, prev_y + radius)) {
		x = prev_x;
		vx = -vx * BOUNCE_KEEP;
	}
	// 2. 往下掉、這一幀底部穿過某個表面（地面、方塊頂、單向平台都算）：彈起來
	if(vy > 0) {
		const double surface = Terrain::surface_below(x, prev_y + radius - 1);
		if(prev_y + radius <= surface && y + radius >= surface) {
			y = surface - radius;
			vy = -vy * BOUNCE_KEEP;
			if(--bounces_left < 0) alive = false;
		}
	}
	// 3. 往上撞到方塊底部：往下彈
	if(vy < 0 && Terrain::any_solid(x - radius, y - radius, x + radius, y + radius)) {
		y = prev_y;
		vy = -vy;
	}
}

void InkBullet::draw() {
	const ALLEGRO_COLOR ink = al_map_rgb(40, 40, 40);
	switch(kind) {
		case ShotKind::LANCE: {
			// 長槍：沿著飛行方向畫一條粗線，尾巴細一點
			const double len = std::sqrt(vx * vx + vy * vy);
			const double ux = vx / len, uy = vy / len;
			al_draw_line(x - ux * 26, y - uy * 26, x, y, al_map_rgb(90, 90, 90), 3);
			al_draw_line(x - ux * 12, y - uy * 12, x + ux * 4, y + uy * 4, ink, 6);
			break;
		}
		case ShotKind::BOUNCE:
			// 炭粉球：實心 + 一圈白色高光，看得出是一顆「球」
			al_draw_filled_circle(x, y, radius, ink);
			al_draw_arc(x, y, radius - 3, -2.2, 1.0, al_map_rgb(150, 150, 150), 1.5);
			break;
		case ShotKind::HOMING: {
			// 追蹤彈：亂亂的小塗鴉球，後面拖一條會抖的尾巴
			al_draw_filled_circle(x, y, radius, ink);
			for(int i = 1; i <= 3; ++i) {
				const double jx = std::sin((frame + i * 7) * 1.3) * 3, jy = std::cos((frame + i * 5) * 1.7) * 3;
				al_draw_filled_circle(x - vx * i * 0.9 + jx, y - vy * i * 0.9 + jy, radius - i * 1.5, al_map_rgba(40, 40, 40, 160));
			}
			break;
		}
		default:
			al_draw_filled_circle(x, y, radius, ink);
			break;
	}
}
