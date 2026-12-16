#include "Block.h"
#include "../data/DataCenter.h"
#include "../level/Level.h"
#include "../player/Player.h"
#include "../doodle/Sketch.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr double EPS       = 0.5;   // 浮點數誤差的容忍值
	constexpr double HATCH_GAP = 14;    // 地面斜線的間距（跟以前背景畫的一樣）
}

Block::Block(double left, double top, double right, double bottom, Style style)
	: Terrain(left, top, right, bottom), style(style) {}

void Block::on_player(Player &p) {
	// 沒碰到就不用處理
	if(!(p.right() > left && p.left() < right && p.bottom() > top && p.top() < bottom))
		return;

	// 判斷「從哪一邊撞進來的」：看上一幀的位置。這比看「現在重疊多少」可靠，
	// 因為掉很快的時候，一幀就可能陷進去好幾 px
	// 1. 上一幀腳底還在我上面 → 是從上面掉下來的：站上去
	if(p.get_vy() >= 0 && p.prev_bottom() <= top + EPS) {
		p.land_on(top);
		return;
	}
	// 2. 上一幀頭頂還在我下面 → 是從下面跳上來的：撞頭
	if(p.get_vy() < 0 && p.prev_top() >= bottom - EPS) {
		p.hit_ceiling(bottom);
		return;
	}
	// 3. 都不是 → 從側面撞到：往「陷得比較淺」的那一邊推出去
	//    不能用「中心點在哪一邊」：地面方塊可能寬 2000 px，主角在坑邊時中心點比較會判斷錯
	const double push_left  = p.right() - left;    // 往左推要推多遠
	const double push_right = right - p.left();    // 往右推要推多遠
	if(push_left < push_right) p.push_out_x(left - p.width());
	else                       p.push_out_x(right);
}

void Block::draw() {
	DataCenter *DC = DataCenter::get_instance();
	if(style == Style::HIDDEN) return;
	if(style == Style::BOX) {
		// 一般方塊：鉛筆外框 + 斜線塗滿
		Sketch::hatch(left, top, right - left, bottom - top);
		Sketch::rect(left, top, right - left, bottom - top);
		return;
	}

	// 地面：只畫「鏡頭看得到的那一段」，地面再長也不會變慢
	const double vl = std::max(left, DC->camera_x);
	const double vr = std::min(right, DC->camera_x + DC->window_width);
	if(vl >= vr) return;
	const double depth = bottom - top;

	// 1. 斜線陰影：每條從左下 (x0, bottom) 畫到右上 (x0 + depth, top)，45 度
	//    起點對齊 HATCH_GAP 的倍數，捲動時斜線才不會跟著畫面走
	//    超出方塊左右邊的部分要截掉（坑裡不能有斜線）：45 度線上，x 每多 1，y 就少 1
	const double start = std::floor((vl - depth) / HATCH_GAP) * HATCH_GAP;
	for(double x0 = start; x0 < vr; x0 += HATCH_GAP) {
		const double a = std::max(x0, vl), b = std::min(x0 + depth, vr);   // 截完剩下的 x 範圍
		if(a >= b) continue;
		al_draw_line(a, bottom - (a - x0), b, bottom - (b - x0), al_map_rgb(190, 188, 180), 1.5);
	}

	// 2. 地面線
	al_draw_line(vl, top, vr, top, al_map_rgb(40, 40, 40), 3);

	// 3. 坑邊：鋸齒狀的「撕破的紙」。世界的最左、最右邊不是坑，不用畫
	auto torn_edge = [&](double x, int dir) {
		for(double y = top; y < top + depth; y += 12) {
			const double j = ((static_cast<int>(y / 12) % 2) ? 5 : -1) * dir;   // 左右交錯，做出鋸齒
			Sketch::line(x, y, x + j, y + 12);
		}
	};
	if(left > 0)            torn_edge(left, 1);
	if(right < DC->world_w)  torn_edge(right, -1);
}
