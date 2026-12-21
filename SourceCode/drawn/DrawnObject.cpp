#include "DrawnObject.h"
#include "../doodle/Doodle.h"
#include "../doodle/Sketch.h"
#include "../shapes/Rectangle.h"
#include "../data/DataCenter.h"
#include "../effect/Burst.h"
#include "../effect/Juice.h"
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
		Sfx::play(Sfx::Id::SLOWMO);
		// 完美彈反（12/21）：先停 4 幀「卡」住，接著 0.4 秒的慢動作，鏡頭往彈反的位置拉近 8% 再彈回來
		Juice::hitstop(4);
		Juice::slowmo(24, 0.35);
		Juice::punch(1.08, 34, hit_x, hit_y);
		Juice::shake(3);
		return Block::PARRY;     // 不會碎：玩家看準時機畫的，獎勵是東西還在、攻擊被彈回去
	}
	Burst::shatter(stroke);
	Sfx::play_at(Sfx::Id::DRAWN_BREAK, hit_x);
	Juice::shake(3);
	alive = false;               // 只標記，真正移除交給 OperationCenter::_remove_dead
	return Block::BREAK;
}

void DrawnObject::draw_birth() const {
	if(age >= BIRTH_FRAMES || stroke.size() < 2) return;
	const Point off = birth_offset();
	const double head = (stroke.size() - 1) * (static_cast<double>(age) + 1) / BIRTH_FRAMES;   // 光現在跑到第幾個點
	const double tail = std::max(0.0, head - stroke.size() * 0.35);                           // 後面拖著 35% 長的尾巴
	// 尾巴：越靠近頭越亮、越粗（預乘 alpha）
	for(size_t i = 1; i < stroke.size() && i <= head; ++i) {
		if(i < tail) continue;
		const float k = static_cast<float>((i - tail) / std::max(1.0, head - tail));   // 0（尾）～1（頭）
		const float a = 0.75f * k;
		al_draw_line(stroke[i - 1].x + off.x, stroke[i - 1].y + off.y, stroke[i].x + off.x, stroke[i].y + off.y,
		             al_map_rgba_f(1.0f * a, 0.82f * a, 0.3f * a, a), 4 + 6 * k);
	}
	// 頭：一顆亮亮的點，外面一圈淡淡的光暈
	const size_t hi = std::min(stroke.size() - 1, static_cast<size_t>(head));
	const float hx = static_cast<float>(stroke[hi].x + off.x), hy = static_cast<float>(stroke[hi].y + off.y);
	al_draw_filled_circle(hx, hy, 14, al_map_rgba_f(0.35f, 0.28f, 0.08f, 0.35f));
	al_draw_filled_circle(hx, hy, 6, al_map_rgba_f(1.0f, 0.95f, 0.7f, 1.0f));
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
