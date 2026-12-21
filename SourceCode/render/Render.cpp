#include "Render.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace {
	constexpr double BASE_W = 800, BASE_H = 600;   // 最小的邏輯畫面：至少要看得到 800×600
	constexpr double MAX_W = 1600;                 // 超寬螢幕最多看到多寬（再寬兩邊留邊）

	float s = 1;
	int pw = 800, ph = 600;
	float ox = 0, oy = 0;
}

namespace Render {
	bool layout(int dw, int dh) {
		DataCenter *DC = DataCenter::get_instance();
		// 基礎縮放：800×600 一定要放得下，所以取「寬能放大幾倍」「高能放大幾倍」裡小的那個
		const double ns = std::max(0.25, std::min(dw / BASE_W, dh / BASE_H));
		// 邏輯寬度：高度固定 600，寬度用掉螢幕剩下的空間（B：視野變寬），但不超過 MAX_W
		const int lw = static_cast<int>(std::min(MAX_W, std::floor(dw / ns)));
		const int npw = static_cast<int>(std::lround(lw * ns)), nph = static_cast<int>(std::lround(BASE_H * ns));
		const bool changed = (std::fabs(ns - s) > 1e-4) || npw != pw || nph != ph || lw != DC->window_width;
		s = static_cast<float>(ns);
		pw = npw;  ph = nph;
		ox = (dw - pw) / 2.0f;
		oy = (dh - ph) / 2.0f;
		DC->window_width = lw;
		DC->window_height = static_cast<int>(BASE_H);
		return changed;
	}
	float scale() { return s; }
	int pixel_w() { return pw; }
	int pixel_h() { return ph; }
	float offset_x() { return ox; }
	float offset_y() { return oy; }

	void use(const ALLEGRO_TRANSFORM &logical) {
		// 先做邏輯座標的變換（例如鏡頭平移），再整個乘上 S。Allegro 的 compose 是「先 t 再 base」
		ALLEGRO_TRANSFORM t = logical, base;
		al_identity_transform(&base);
		al_scale_transform(&base, s, s);
		al_compose_transform(&t, &base);
		al_use_transform(&t);
	}

	void screen() {
		ALLEGRO_TRANSFORM t;
		al_identity_transform(&t);
		use(t);
	}

	void clip_world(double left, double top, double width, double height) {
		DataCenter *DC = DataCenter::get_instance();
		const double k = DC->zoom * s;   // 世界 1 px = 螢幕幾個像素：鏡頭縮放 × 基礎縮放
		const int x = static_cast<int>(std::floor((left - DC->camera_x) * k));
		const int y = static_cast<int>(std::floor((top - DC->camera_y) * k));
		const int w = std::max(0, static_cast<int>(std::ceil(width * k)));
		const int h = std::max(0, static_cast<int>(std::ceil(height * k)));
		al_set_clipping_rectangle(x, y, w, h);
	}

	void reset_clip() {
		ALLEGRO_BITMAP *target = al_get_target_bitmap();
		al_set_clipping_rectangle(0, 0, al_get_bitmap_width(target), al_get_bitmap_height(target));
	}
}

namespace Text {
	void draw(const ALLEGRO_FONT *font, ALLEGRO_COLOR color, float x, float y, int flags, const char *text) {
		const ALLEGRO_FONT *hi = FontCenter::get_instance()->sharp(font);
		const float k = FontCenter::get_instance()->sharp_factor();
		if(!hi || k <= 1.01f) {   // 視窗模式（S = 1）：直接畫，跟以前一樣
			al_draw_text(font, color, x, y, flags, text);
			return;
		}
		// 大字型是 k 倍大：先縮小 1/k，再接上目前的變換。位置也乘上 k，縮完剛好回到 (x, y)
		ALLEGRO_TRANSFORM saved, t;
		al_copy_transform(&saved, al_get_current_transform());
		al_identity_transform(&t);
		al_scale_transform(&t, 1 / k, 1 / k);
		al_compose_transform(&t, &saved);
		al_use_transform(&t);
		al_draw_text(hi, color, x * k, y * k, flags, text);
		al_use_transform(&saved);
	}

	void drawf(const ALLEGRO_FONT *font, ALLEGRO_COLOR color, float x, float y, int flags, const char *format, ...) {
		char buf[512];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buf, sizeof(buf), format, args);
		va_end(args);
		draw(font, color, x, y, flags, buf);
	}
}
