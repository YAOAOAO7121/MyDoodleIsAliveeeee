#include "Doodle.h"
#include "../Utils.h"
#include "Sketch.h"
#include <cstdlib>
#include <allegro5/allegro_primitives.h>

namespace {

	// 一筆畫成一條鉛筆線：先把每個點依 seed 抖動，再用線段連起來
	void pencil_pass(const std::vector<Point> &s, unsigned stroke_id, float ox, float oy,
	                 unsigned seed, float thickness, ALLEGRO_COLOR c, bool round_joints) {
		float px = 0, py = 0;
		for(size_t i = 0; i < s.size(); ++i) {
			const unsigned key = stroke_id * 4096u + static_cast<unsigned>(i);
			// Sketch::noise 是「可重現的亂數」：同樣的 (key, salt) 永遠得到同樣的值。
			// 不用 rand() 的原因：rand() 每次都不一樣，同一個姿勢重畫時線條會亂跳；
			// 用雜湊函數的話，同一個姿勢永遠長一樣，只有「換姿勢」時才會動，看起來才像手繪動畫。
			const float x = ox + s[i].x + Sketch::noise(key, seed * 2)     * Doodle::JITTER;
			const float y = oy + s[i].y + Sketch::noise(key, seed * 2 + 1) * Doodle::JITTER;
			if(round_joints) al_draw_filled_circle(x, y, thickness / 2, c);
			if(i > 0) al_draw_line(px, py, x, y, c, thickness);
			px = x; py = y;
		}
	}
}

Doodle::Doodle(const Strokes &local_strokes, int w, int h, const std::vector<int> &colors)
	: strokes(local_strokes), colors(colors), width(w), height(h) {
	ALLEGRO_BITMAP *prev_target = al_get_target_bitmap();   // ① 記住原本的目標（螢幕）

	// 每個抖動姿勢烘焙一張：之後每幀只要貼圖，不用重畫幾百條線
	for(int f = 0; f < BOIL_FRAMES; ++f) {
		bitmaps[f] = al_create_bitmap(width * BAKE, height * BAKE);   // 2 倍解析度
		GAME_ASSERT(bitmaps[f], "failed to create doodle bitmap.");
		al_set_target_bitmap(bitmaps[f]);                    // ② 之後的 al_draw 都畫進這張
		al_clear_to_color(al_map_rgba(0, 0, 0, 0));          // ③ 全透明，再畫筆畫
		ALLEGRO_TRANSFORM t;                                 //    筆畫座標不變，整個放大 BAKE 倍畫進去
		al_identity_transform(&t);
		al_scale_transform(&t, BAKE, BAKE);
		al_use_transform(&t);                                //    （每張 bitmap 有自己的變換，不會影響別人）
		draw_strokes(strokes, 0, 0, f, colors);
	}

	al_set_target_bitmap(prev_target);                       // ④ 切回去，否則之後整個遊戲都畫進這張圖
}

Doodle::~Doodle() {
	for(ALLEGRO_BITMAP *b : bitmaps)
		if(b) al_destroy_bitmap(b);
}

void Doodle::draw_strokes(const Strokes &strokes, float ox, float oy, int seed, const std::vector<int> &colors) {
	for(size_t s = 0; s < strokes.size(); ++s) {
		const unsigned id = static_cast<unsigned>(s);
		// 這一筆的顏料：沒有給顏色的就是鉛筆（Paint 0 = 原本的鉛筆灰）
		// 顏色帶一點透明，重疊的地方會比較深，像真的鉛筆／色鉛筆
		const int paint = s < colors.size() ? colors[s] : Paint::PENCIL;
		// 第一層：主線，比較深、比較粗，轉角畫圓讓線條連續
		pencil_pass(strokes[s], id, ox, oy, seed, LINE_THICKNESS, Paint::color(paint, 0.85f), true);
		// 第二層：用「另一組抖動」再描一條細淡的線，做出鉛筆重複描線的毛邊感
		pencil_pass(strokes[s], id, ox, oy, seed + 101, 1.2f, Paint::color(paint, 0.45f), false);
	}
}
