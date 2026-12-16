#ifndef STROKERECORDER_H_INCLUDED
#define STROKERECORDER_H_INCLUDED

#include <functional>
#include <vector>
#include "../shapes/Point.h"

/**
 * 記錄「一筆」的元件：按下開始、按著加點（太近不加）、放開結束，每加一段都要先付費。
 * 畫角色的畫布（DoodleCanvas）和關卡中的畫筆（FieldDrawer）都擁有一個，共用同一套規則。
 * 它不知道座標是螢幕還是世界、也不知道錢從哪裡扣：這兩件事由擁有它的類別決定。
 */
class StrokeRecorder
{
public:
	static constexpr double MIN_POINT_GAP = 3.0;   // 離上一個點至少幾 px 才記錄
	static constexpr double START_COST    = 4.0;   // 起筆費：防止狂點

	// 付費函式：傳入要花的量，付得起就扣掉並回傳 true，付不起回傳 false
	using PayFn = std::function<bool(double)>;

	// 每幀呼叫。pos：筆尖位置；now / prev：這一幀和上一幀有沒有按著
	// 回傳 true 代表「這一幀剛畫完一筆」，可以用 take() 拿走
	bool update(const Point &pos, bool now, bool prev, const PayFn &pay);

	bool is_drawing() const { return drawing; }
	const std::vector<Point> &current() const { return stroke; }   // 正在畫的那一筆
	std::vector<Point> take();                                      // 拿走剛畫完的那一筆
	void cancel() { stroke.clear(); drawing = false; }

private:
	std::vector<Point> stroke;
	bool drawing = false;
};

#endif
