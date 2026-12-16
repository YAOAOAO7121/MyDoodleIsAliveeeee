#ifndef DOODLECANVAS_H_INCLUDED
#define DOODLECANVAS_H_INCLUDED

#include <memory>
#include "Doodle.h"
#include "StrokeRecorder.h"

/**
 * 畫角色畫面的「畫圖工具」：讀滑鼠、記錄筆畫、把正在畫的線畫出來。
 * 只在 Game 的 DRAW 狀態使用。畫完由 create_doodle() 產出成品。
 */
class DoodleCanvas
{
public:
	void update();
	void draw();
	void reset();                                  // 清空畫布、補滿墨水
	bool is_empty() const { return strokes.empty(); }
	std::unique_ptr<Doodle> create_doodle() const; // 把目前的筆畫做成 Doodle 成品
	int get_paint() const { return paint; }
private:
	void update_palette();           // 選顏料：點調色盤、或按 1～6
	void draw_palette();

	bool spend_ink(double amount);   // 墨水夠就扣掉並回傳 true；不夠就什麼都不做，回傳 false

	Strokes strokes;                 // 已經畫完的筆畫（螢幕座標）
	std::vector<int> colors;         // 每一筆的顏料編號，跟 strokes 一一對應
	int paint = 0;                   // 現在拿的是哪一號顏料（0 = 鉛筆）
	StrokeRecorder recorder;         // 負責記錄「正在畫的這一筆」（組合：跟 FieldDrawer 共用同一套規則）
	double ink_used = 0;             // 已經用掉的炭粉（線長，單位 px）
};

#endif