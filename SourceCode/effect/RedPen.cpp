#include "RedPen.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr float PI = 3.14159265f;
	constexpr int SEGMENTS = 18;   // 一筆切成幾段小線段：段數越多越圓滑

	// 筆畫的粗細隨位置變化：u = 0（下筆）和 u = 1（提筆）比較細，中間最粗
	float width_at(float u, float width) {
		return width * (0.35f + 0.65f * std::sin(PI * u));
	}

	// 把一串點畫成一條「粗細會變」的線，只畫到進度 t
	// 每一小段用 al_draw_line，接縫處補一個圓點，粗線轉彎時才不會出現缺口
	template <typename PointAt>
	void draw_path(PointAt point_at, float t, float width) {
		const ALLEGRO_COLOR c = RedPen::color();
		t = std::max(0.0f, std::min(t, 1.0f));
		for(int i = 0; i < SEGMENTS; ++i) {
			const float u0 = static_cast<float>(i) / SEGMENTS;
			if(u0 >= t) break;                                   // 這一段還沒寫到
			const float u1 = std::min(static_cast<float>(i + 1) / SEGMENTS, t);
			float x0, y0, x1, y1;
			point_at(u0, x0, y0);
			point_at(u1, x1, y1);
			const float w = width_at((u0 + u1) / 2, width);
			al_draw_line(x0, y0, x1, y1, c, w);
			al_draw_filled_circle(x1, y1, w / 2, c);
		}
	}
}

ALLEGRO_COLOR RedPen::color() { return al_map_rgb(214, 32, 38); }

void RedPen::stroke(float x0, float y0, float x1, float y1, float t, float width) {
	// 彎曲：沿著筆畫的「垂直方向」往外推一點，推最多的是中間（sin 在 0.5 最大）
	const float dx = x1 - x0, dy = y1 - y0;
	const float len = std::sqrt(dx * dx + dy * dy);
	const float nx = (len > 0) ? -dy / len : 0, ny = (len > 0) ? dx / len : 0;   // 垂直方向的單位向量
	const float bend = len * 0.06f;
	draw_path([&](float u, float &x, float &y) {
		const float b = bend * std::sin(PI * u);
		x = x0 + dx * u + nx * b;
		y = y0 + dy * u + ny * b;
	}, t, width);
}

void RedPen::cross(float cx, float cy, float s, float t) {
	const float w = std::max(3.0f, s * 0.28f);
	// 兩筆的端點故意不對稱，手寫的叉叉不會剛好是正 X
	stroke(cx - s, cy - s * 0.9f, cx + s * 0.9f, cy + s, t * 2, w);                 // 第一筆：0 ~ 0.5
	if(t > 0.5f)
		stroke(cx + s * 0.95f, cy - s, cx - s * 0.85f, cy + s * 0.95f, t * 2 - 1, w); // 第二筆：0.5 ~ 1
}

void RedPen::circle(float cx, float cy, float r, float t) {
	const float start = -2.4f;                 // 從左上開始
	const float sweep = 2 * PI * 1.08f;        // 多畫 8%，頭尾交疊
	draw_path([&](float u, float &x, float &y) {
		const float a = start + sweep * u;
		const float rr = r * (1 + 0.06f * std::sin(a * 2));   // 半徑微微變化：手畫的圈不是正圓
		x = cx + rr * std::cos(a);
		y = cy + rr * std::sin(a) * 0.85f;                    // 稍微扁一點
	}, t, std::max(2.5f, r * 0.12f));
}
