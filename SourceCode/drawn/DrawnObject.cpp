#include "DrawnObject.h"
#include "../doodle/Doodle.h"
#include "../doodle/Sketch.h"
#include "../shapes/Rectangle.h"
#include "../data/DataCenter.h"
#include "../effect/Burst.h"
#include "../audio/Sfx.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>

DrawnObject::DrawnObject(const std::vector<Point> &s) : stroke(s) {
	// 外框和平均高度：只算一次，存起來給子類別用
	left = right = s[0].x;
	top = bottom = s[0].y;
	double sum_y = 0;
	for(const Point &p : s) {
		left = std::min(left, p.x);   right  = std::max(right, p.x);
		top  = std::min(top, p.y);    bottom = std::max(bottom, p.y);
		sum_y += p.y;
	}
	mean_y = sum_y / s.size();
	shape = std::make_unique<Rectangle>(left, top, right, bottom);
}

void DrawnObject::draw() {
	Doodle::draw_strokes({ stroke }, 0, 0, Sketch::seed());
}

DrawnObject::Block DrawnObject::take_hit(double hit_x, double hit_y) {
	if(is_fresh()) {
		Burst::perfect(hit_x, hit_y);
		Sfx::play_at(Sfx::Id::PERFECT, hit_x);
		return Block::PARRY;     // 不會碎：玩家看準時機畫的，獎勵是東西還在、攻擊被彈回去
	}
	Burst::shatter(stroke);
	Sfx::play_at(Sfx::Id::DRAWN_BREAK, hit_x);
	alive = false;               // 只標記，真正移除交給 OperationCenter::_remove_dead
	return Block::BREAK;
}

DrawnObject *DrawnObject::blocker(const Shape &area) {
	for(auto &d : DataCenter::get_instance()->drawn)
		if(d->is_alive() && d->can_block() && area.overlap(*d->shape))
			return d.get();
	return nullptr;
}

void DrawnObject::draw_parry_hint() const {
	if(!can_block() || !is_fresh()) return;
	// 越接近時間到越淡（預乘 alpha）
	const float a = 0.55f * (1.0f - static_cast<float>(age) / (PARRY_FRAMES + 1));
	const ALLEGRO_COLOR c = al_map_rgba_f(0.3f * a, 0.55f * a, 1.0f * a, a);
	for(size_t i = 1; i < stroke.size(); ++i)
		al_draw_line(stroke[i - 1].x, stroke[i - 1].y, stroke[i].x, stroke[i].y, c, 9);
}
