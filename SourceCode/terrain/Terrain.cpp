#include "Terrain.h"
#include "../data/DataCenter.h"
#include "../level/Level.h"
#include "../shapes/Rectangle.h"
#include <cmath>

namespace {
	constexpr double FEET_TOLERANCE = 2.0;   // 腳底跟表面差 2 px 以內，都算「站在上面」（浮點數不會剛好相等）
}

Terrain::Terrain(double left, double top, double right, double bottom)
	: left(left), top(top), right(right), bottom(bottom) {
	shape = std::make_unique<Rectangle>(left, top, right, bottom);
}

bool Terrain::supports(double x, double feet_y) const {
	if(removed || !is_floor()) return false;   // 拿掉的、不是地板的（禁畫區、開關）都踩不住
	return x >= left && x <= right && std::fabs(feet_y - top) <= FEET_TOLERANCE;
}

bool Terrain::any_support(double x, double feet_y) {
	for(auto &t : DataCenter::get_instance()->terrain)
		if(t->supports(x, feet_y)) return true;
	return false;
}

bool Terrain::any_solid(double l, double t, double r, double b) {
	for(auto &ter : DataCenter::get_instance()->terrain) {
		if(ter->removed || !ter->is_solid()) continue;
		// 兩個矩形「有重疊」= 左右有重疊 而且 上下有重疊。用 < 而不是 <=：剛好貼著邊不算撞到
		if(l < ter->right && r > ter->left && t < ter->bottom && b > ter->top)
			return true;
	}
	return false;
}

double Terrain::surface_below(double x, double from_y) {
	double best = Level::GROUND_Y;   // 什麼都沒找到，就當作站在地面高度
	bool found = false;
	for(auto &t : DataCenter::get_instance()->terrain) {
		if(t->removed || !t->is_floor()) continue;
		if(x < t->left || x > t->right) continue;
		if(t->top < from_y - FEET_TOLERANCE) continue;              // 在 from_y 上面的不算
		if(!found || t->top < best) { best = t->top; found = true; }   // 剩下的裡面挑最上面的（y 最小）
	}
	return best;
}

void Terrain::signal(int group) {
	// 開關不用知道閘門在哪：大聲喊一次「第 group 組！」，是那一組的閘門自己會打開（多型：只有 Gate 會理）
	for(auto &t : DataCenter::get_instance()->terrain)
		if(!t->removed) t->on_signal(group);
}

Terrain *Terrain::no_draw_at(double x, double y) {
	for(auto &t : DataCenter::get_instance()->terrain)
		if(!t->removed && t->forbids_drawing() && x >= t->left && x <= t->right && y >= t->top && y <= t->bottom)
			return t.get();
	return nullptr;
}
