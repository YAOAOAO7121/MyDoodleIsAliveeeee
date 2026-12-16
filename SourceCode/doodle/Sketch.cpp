#include "Sketch.h"
#include "../render/Render.h"
#include "Doodle.h"
#include "../data/DataCenter.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
	constexpr float STEP = 10.0f;          // 長線每隔幾 px 插一個點，抖動才看得出來
	constexpr float TEXT_JITTER = 1.0f;    // 每個字母最多偏移幾 px
	constexpr float HATCH_GAP = 6.0f;      // 斜線陰影的間距
	constexpr float PI = 3.14159265f;

	// 把一條線段切成好幾個點：只有兩個端點的話，整條線只會一起平移，看不出手繪的彎曲
	std::vector<Point> subdivide(float x1, float y1, float x2, float y2) {
		const float len = std::hypot(x2 - x1, y2 - y1);
		const int n = std::max(1, static_cast<int>(len / STEP));
		std::vector<Point> pts;
		for(int i = 0; i <= n; ++i) {
			const float t = static_cast<float>(i) / n;
			pts.push_back(Point(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t));
		}
		return pts;
	}

	std::vector<Point> ring(float cx, float cy, float r) {
		const int n = std::max(10, static_cast<int>(2 * PI * r / 6));
		std::vector<Point> pts;
		for(int i = 0; i <= n; ++i) {                 // 多畫一個點回到起點，圓才是封閉的
			const float a = 2 * PI * i / n;
			pts.push_back(Point(cx + r * std::cos(a), cy + r * std::sin(a)));
		}
		return pts;
	}
}

float Sketch::noise(unsigned key, unsigned salt) {
	unsigned h = key * 374761393u + salt * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return (h & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
}

int Sketch::seed() {
	return Doodle::boil_frame(DataCenter::get_instance()->tick);
}

void Sketch::line(float x1, float y1, float x2, float y2) {
	Doodle::draw_strokes({ subdivide(x1, y1, x2, y2) }, 0, 0, seed());
}

void Sketch::rect(float x, float y, float w, float h) {
	// 四條邊各自是一筆，轉角會像手畫的一樣有點交錯
	Doodle::draw_strokes({
		subdivide(x - 2, y, x + w + 1, y),
		subdivide(x + w, y - 1, x + w, y + h + 2),
		subdivide(x + w + 2, y + h, x - 1, y + h),
		subdivide(x, y + h + 1, x, y - 2),
	}, 0, 0, seed());
}

void Sketch::hatch(float x, float y, float w, float h) {
	if(w <= 0 || h <= 0) return;
	// 45 度斜線：第 i 條從 (s, 底) 往右上畫到 (s + h, 頂)，超出左右邊界的部分要切掉
	Strokes lines;
	for(float s = x - h; s < x + w; s += HATCH_GAP) {
		const float x_from = std::max(s, x);              // 左邊界
		const float x_to   = std::min(s + h, x + w);      // 右邊界
		if(x_to <= x_from) continue;
		// 斜率 = -1：x 每往右 1，y 就往上 1
		lines.push_back({ Point(x_from, y + h - (x_from - s)), Point(x_to, y + h - (x_to - s)) });
	}
	Doodle::draw_strokes(lines, 0, 0, seed());
}

void Sketch::circle(float cx, float cy, float r) {
	Doodle::draw_strokes({ ring(cx, cy, r) }, 0, 0, seed());
}

void Sketch::scribble_dot(float cx, float cy, float r) {
	// 三圈越來越小的圓疊在一起，看起來像用鉛筆把圓塗滿
	Doodle::draw_strokes({ ring(cx, cy, r), ring(cx, cy, r * 0.62f), ring(cx, cy, r * 0.25f) }, 0, 0, seed());
}

void Sketch::text(const ALLEGRO_FONT *font, ALLEGRO_COLOR color,
                  float x, float y, int align, const char *str) {
	const int s = seed();
	const float total = al_get_text_width(font, str);
	float cursor = x;
	if(align == ALLEGRO_ALIGN_CENTRE) cursor = x - total / 2;
	else if(align == ALLEGRO_ALIGN_RIGHT) cursor = x - total;

	// 第二次描線：顏色變淡（premultiplied，所以 r g b a 都乘上同一個比例）
	ALLEGRO_COLOR faint = color;
	faint.r *= 0.4f; faint.g *= 0.4f; faint.b *= 0.4f; faint.a *= 0.4f;

	// 一個字母一個字母畫，每個字母依 (位置, 姿勢) 得到自己的偏移
	char ch[2] = { 0, 0 };
	const size_t n = std::strlen(str);
	for(size_t i = 0; i < n; ++i) {
		ch[0] = str[i];
		const unsigned key = static_cast<unsigned>(i) * 31u + 7u;
		const float dx = noise(key, s * 2)     * TEXT_JITTER;
		const float dy = noise(key, s * 2 + 1) * TEXT_JITTER;
		Text::draw(font, color, cursor + dx, y + dy, ALLEGRO_ALIGN_LEFT, ch);   // Text::draw：全螢幕時字也是銳利的
		Text::draw(font, faint, cursor + dx + 0.8f, y + dy + 0.6f, ALLEGRO_ALIGN_LEFT, ch);
		cursor += al_get_text_width(font, ch);
	}
}
