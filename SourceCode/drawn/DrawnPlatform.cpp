#include "DrawnPlatform.h"
#include "../player/Player.h"
#include "../shapes/Rectangle.h"
#include <algorithm>

namespace {
	constexpr double MIN_HALF_THICK = 6;   // 擋攻擊用的碰撞框至少 12 px 厚：一條平平的線只有 1～2 px，圈圈很容易從縫裡鑽過去
}

DrawnPlatform::DrawnPlatform(const std::vector<Point> &stroke) : DrawnObject(stroke) {
	// 只改碰撞框（shape），站上去用的還是 mean_y：主角站的高度不變
	const double half = std::max((bottom - top) / 2, MIN_HALF_THICK);
	const double mid = (top + bottom) / 2;
	shape = std::make_unique<Rectangle>(left, mid - half, right, mid + half);
}

void DrawnPlatform::on_player(Player &p) {
	const double surface = mean_y;   // 斜斜的線，就當成在平均高度的一塊平台

	// 單向平台的四個條件：
	const bool falling      = p.get_vy() > 0;                       // ① 正在往下掉
	const bool was_above    = p.prev_bottom() <= surface;           // ② 上一幀腳底還在平台上方
	const bool now_below    = p.bottom() >= surface;                // ③ 這一幀腳底已經到平台或更低
	const bool overlap_x    = p.right() > left && p.left() < right; // ④ 左右有重疊

	if(falling && was_above && now_below && overlap_x && !p.drops_through(surface))   // 按了 S：這一層讓主角穿過去
		p.land_on(surface);
}