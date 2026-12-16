#ifndef RENDER_H_INCLUDED
#define RENDER_H_INCLUDED

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>

/**
 * 畫面解析度（12/14 全螢幕變清楚）。
 *
 * 以前：全部畫在一張 800×600 的圖上，再整張放大到螢幕 → 全螢幕時又大又糊。
 * 現在：直接用「螢幕的實際像素」畫。遊戲裡的座標還是一樣的「邏輯座標」（高度固定 600），
 *       只是每次畫之前先乘上一個「基礎縮放」S（螢幕高度 ÷ 600）。
 *       線條、圓、斜線這些用程式畫的東西是向量，乘上 S 之後還是銳利的。
 *       全螢幕時寬度跟著螢幕比例變寬（16:9 → 約 1067），看到的關卡比較寬，不是只有放大。
 *
 * 規則：所有 al_use_transform 都改成 Render::use；要回到「螢幕座標」用 Render::screen()；
 *       裁切用 Render::clip_world()，不要直接呼叫 al_set_clipping_rectangle（它吃的是像素）。
 */
namespace Render {
	// 依視窗大小重新計算：基礎縮放、邏輯寬度、留邊。回傳 true = 有變（要重建 backbuffer、重載字型）
	bool layout(int display_w, int display_h);
	float scale();                         // 基礎縮放 S：1 個邏輯 px = 幾個螢幕像素
	int pixel_w();                         // backbuffer 的像素大小
	int pixel_h();
	float offset_x();                      // backbuffer 貼到視窗上的位置（太寬或太高時置中留邊）
	float offset_y();

	void use(const ALLEGRO_TRANSFORM &logical);   // 套用「邏輯座標的變換 × 基礎縮放」
	void screen();                                // 螢幕座標（只有基礎縮放）
	// 裁切：給世界座標的矩形（會減掉鏡頭、乘上 S，換成像素）
	void clip_world(double left, double top, double width, double height);
	void reset_clip();
}

/**
 * 畫字：取代 al_draw_text / al_draw_textf。
 * 字型的字形是載入時就畫好的小圖片，直接乘上 S 放大會糊。
 * 所以 FontCenter 另外載入一份「放大 S 倍」的字型，這裡畫字時改用大的那份、再把變換縮回 1/S：
 * 位置、大小跟原本一模一樣，但每個字都是 1:1 畫在螢幕像素上，所以是銳利的。
 * 量字寬（al_get_text_width）照舊用原本的字型，排版的數字都不用改。
 */
namespace Text {
	void draw(const ALLEGRO_FONT *font, ALLEGRO_COLOR color, float x, float y, int flags, const char *text);
	void drawf(const ALLEGRO_FONT *font, ALLEGRO_COLOR color, float x, float y, int flags, const char *format, ...);
}

#endif
