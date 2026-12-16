#include "Ledge.h"
#include "../player/Player.h"
#include "../doodle/Sketch.h"

Ledge::Ledge(double x, double y, double width) : Terrain(x, y, x + width, y + THICKNESS) {}

void Ledge::on_player(Player &p) {
	// 跟 DrawnPlatform 一樣的四個條件：往下掉、上一幀在上面、這一幀到了或穿過、左右有重疊
	const bool falling   = p.get_vy() > 0;
	const bool was_above = p.prev_bottom() <= top;
	const bool now_below = p.bottom() >= top;
	const bool overlap_x = p.right() > left && p.left() < right;
	if(falling && was_above && now_below && overlap_x && !p.drops_through(top))   // 按了 S：這一層讓主角穿過去
		p.land_on(top);
}

void Ledge::draw() {
	// 像一把尺：鉛筆外框 + 斜線
	Sketch::hatch(left, top, right - left, THICKNESS);
	Sketch::rect(left, top, right - left, THICKNESS);
}
