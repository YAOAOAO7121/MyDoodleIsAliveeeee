#include "DrawnWall.h"
#include "../player/Player.h"
#include "../enemy/Enemy.h"
#include "../shapes/Rectangle.h"
#include <algorithm>

namespace {
	constexpr double MIN_HALF_WIDTH = 8;   // 牆至少 16 px 寬：一條細線的話，跑快一點就會直接穿過去
}

DrawnWall::DrawnWall(const std::vector<Point> &stroke) : DrawnObject(stroke) {
	const double mid = (left + right) / 2;
	const double half = std::max((right - left) / 2, MIN_HALF_WIDTH);
	wall_left = mid - half;
	wall_right = mid + half;
	shape = std::make_unique<Rectangle>(wall_left, top, wall_right, bottom);   // 用加寬後的大小
}

void DrawnWall::on_player(Player &p) {
	const bool overlap = p.right() > wall_left && p.left() < wall_right &&
	                     p.bottom() > top && p.top() < bottom;
	if(!overlap) return;

	// 1. 從上面掉下來：站在牆頂（跟平台同一套判斷）
	if(p.get_vy() > 0 && p.prev_bottom() <= top) {
		p.land_on(top);
		return;
	}
	// 2. 否則是從側面撞到：看主角中心在牆的哪一邊，就推回哪一邊
	if(p.center_x() < (wall_left + wall_right) / 2)
		p.push_out_x(wall_left - p.width());
	else
		p.push_out_x(wall_right);
}

void DrawnWall::on_enemy(Enemy &e) {
	if(e.shape->overlap(*shape))
		e.hit_wall(wall_left, wall_right);
}