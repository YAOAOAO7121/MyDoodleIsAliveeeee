#ifndef SKETCH_H_INCLUDED
#define SKETCH_H_INCLUDED

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>

/**
 * 鉛筆塗鴉風格的繪圖工具：線、框、圓、斜線陰影、文字都會微微抖動。
 * 形狀類的函式會先把圖形拆成一串點，再交給 Doodle::draw_strokes()，
 * 所以 HUD 和玩家畫的角色是同一種筆觸、同一個抖動節奏。
 * 抖動姿勢由 DataCenter::tick（全域幀數）決定。
 */
namespace Sketch
{
	// 可重現的亂數：同樣的 (key, salt) 永遠得到同樣的值，範圍 -1 ~ 1
	float noise(unsigned key, unsigned salt);

	// 目前的抖動姿勢編號（所有東西一起換姿勢，畫面才有一致的手繪節奏）
	int seed();

	void line(float x1, float y1, float x2, float y2);
	void rect(float x, float y, float w, float h);                 // 外框
	void hatch(float x, float y, float w, float h);                // 鉛筆斜線塗滿（代替實心填色）
	void circle(float cx, float cy, float r);                       // 圓圈外框
	void scribble_dot(float cx, float cy, float r);                 // 亂塗塗滿的圓（代替實心圓）

	// 文字：每個字母各自抖動，再淡淡地描第二次
	void text(const ALLEGRO_FONT *font, ALLEGRO_COLOR color,
	          float x, float y, int align, const char *str);
}

#endif
