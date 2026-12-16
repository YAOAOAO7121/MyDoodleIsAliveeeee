#ifndef BURST_H_INCLUDED
#define BURST_H_INCLUDED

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
	void update();
	void draw();      // 世界座標（要在鏡頭變換之下呼叫）
	void clear();     // 換關、重來時清掉
	int count();      // 目前有幾個效果（測試用）
}

#endif
