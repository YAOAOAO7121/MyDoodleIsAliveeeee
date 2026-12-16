#ifndef DOODLE_H_INCLUDED
#define DOODLE_H_INCLUDED

#include <vector>
#include <allegro5/allegro.h>
#include "../shapes/Point.h"
#include "Paint.h"

// 一組筆畫：外層 = 好幾筆，內層 = 一筆裡的一串點
using Strokes = std::vector<std::vector<Point>>;

/**
 * 畫好的塗鴉「成品」：local 座標的筆畫 + 烘焙好的 bitmap。
 * 風格是會抖動的鉛筆線：同一組筆畫烘焙成 BOIL_FRAMES 張「抖動位置不同」的圖，輪流播放。
 * 由 DoodleCanvas::create_doodle() 建立，交給 Player 持有。
 */
class Doodle
{
public:
	static constexpr float LINE_THICKNESS = 3.0f;   // 鉛筆主線的粗細
	static constexpr float JITTER = 1.3f;           // 每個點最多偏移幾 px（抖動幅度）
	static constexpr float PAD = LINE_THICKNESS / 2 + JITTER + 2;  // 外框要留的邊距，抖動後才不會被切掉
	static constexpr int   BOIL_FRAMES = 3;         // 抖動有幾種姿勢
	static constexpr int   BOIL_INTERVAL = 8;       // 每幾幀換下一個姿勢（60 幀 ÷ 8 ≈ 每秒 7.5 次）
	// 烘焙的解析度：圖片是 2 倍大（寬 × 2、高 × 2），全螢幕放大時才不會糊。
	// 所以畫的時候要縮回 1/BAKE：get_bitmap() 拿到的圖，像素大小是 get_width() × BAKE
	static constexpr int   BAKE = 2;

	// colors：每一筆用哪一號顏料（見 Paint.h），跟 strokes 一一對應。
	// 不給（空的）就全部用鉛筆，所以舊的呼叫方式完全不用改
	Doodle(const Strokes &local_strokes, int w, int h, const std::vector<int> &colors = {});
	~Doodle();

	// 禁止複製：兩個 Doodle 拿著同一批 bitmap，會被 al_destroy_bitmap 兩次而當掉
	Doodle(const Doodle &) = delete;
	Doodle &operator=(const Doodle &) = delete;

	// 用鉛筆風格把一組筆畫畫到「目前的繪圖目標」上；seed 決定這一次的抖動姿勢
	// colors 同上：空的 = 全部鉛筆；比 strokes 短的話，後面的筆畫也用鉛筆
	static void draw_strokes(const Strokes &strokes, float ox, float oy, int seed, const std::vector<int> &colors = {});
	// 由「累計幀數」算出現在該用第幾個抖動姿勢
	static int boil_frame(int tick) { return (tick / BOIL_INTERVAL) % BOIL_FRAMES; }

	ALLEGRO_BITMAP *get_bitmap(int boil = 0) const { return bitmaps[boil % BOIL_FRAMES]; }
	int get_width() const { return width; }
	int get_height() const { return height; }
	const Strokes &get_strokes() const { return strokes; }
	const std::vector<int> &get_colors() const { return colors; }   // 存檔時要用

private:
	Strokes strokes;                              // local 座標：外框左上角 = (0, 0)
	std::vector<int> colors;                      // 每一筆的顏料編號
	int width, height;
	ALLEGRO_BITMAP *bitmaps[BOIL_FRAMES] = {};    // 每個抖動姿勢一張
};

#endif
