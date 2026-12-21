#ifndef BURST_H_INCLUDED
#define BURST_H_INCLUDED

#include <string>
#include <vector>
#include "../shapes/Point.h"

/**
 * 一次性的畫面效果（12/15 新增）：畫的東西碎掉的碎片、完美彈反的「PERFECT!」。
 *
 * 為什麼不放在 DrawnObject 裡？碎掉的那一刻物件就死了，下一幀會被 OperationCenter 刪掉，
 * 它身上的東西也一起消失。碎片要「比物件活得久」，所以交給一個獨立的地方管。
 * 寫成 namespace + 檔案裡的 static 清單（跟 Debug 一樣）：全遊戲只需要一份，不用 new 物件。
 * 純粹是畫面效果，不參與任何碰撞。
 */
namespace Burst {
	void shatter(const std::vector<Point> &stroke);   // 這一筆碎成好幾段，往外噴、往下掉
	void perfect(double x, double y);                  // 完美彈反：擴散的圈 + 往上飄的 PERFECT!
	// 12/21：打中的一瞬間，一個白色的放射狀星星
	void spark(double x, double y);
	// 12/21：墨水濺射。(dir_x, dir_y) = 主要噴的方向（子彈飛的方向），n 顆，power 越大噴越遠
	void splash(double x, double y, double dir_x, double dir_y, int n = 10, double power = 1.0);
	// 12/21：往上飄的一行字（LONG ONLY!、CHECK!、CRITICAL x2!……），顏色用 0～1 的 r g b
	void text(double x, double y, const std::string &msg, float r = 0.2f, float g = 0.2f, float b = 0.2f);
	// 12/21：在矩形上用鉛筆來回亂塗（「塗掉」的效果）。progress 0～1 = 塗到第幾筆，strokes = 總共幾筆。
	// 只是畫，不存任何東西：倒下的小怪和 Boss 都用它
	void draw_scribble(double left, double top, double width, double height, double progress, int strokes, float thickness);
	// 12/21：一塊矩形碎掉（草稿牆、被劃掉的地板）：外框和裡面的斜線一起碎成鉛筆碎片
	void rubble(double left, double top, double right, double bottom);
	void update();
	void draw();      // 世界座標（要在鏡頭變換之下呼叫）
	void clear();     // 換關、重來時清掉
	int count();      // 目前有幾個效果（測試用）
}

#endif
