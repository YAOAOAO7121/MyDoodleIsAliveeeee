#include "StrokeRecorder.h"
#include <utility>
#include "../audio/Sfx.h"

bool StrokeRecorder::update(const Point &pos, bool now, bool prev, const PayFn &pay) {
	if(now && !prev) {
		// 剛按下：付得起起筆費才開新的一筆
		stroke.clear();
		if(pay(START_COST)) {
			stroke.push_back(pos);
			drawing = true;
		}
	}
	else if(now && drawing) {
		// 按著，而且這一筆有成功開始：離上一個點夠遠、付得起這段長度，才加點
		const double d = Point::dist(stroke.back(), pos);
		if(d >= MIN_POINT_GAP && pay(d)) {
			stroke.push_back(pos);
			// 沙沙聲寫在這裡：畫主角（DoodleCanvas）和關卡裡畫東西（FieldDrawer）都用這個 recorder，
			// 寫一次兩邊都有。而且只有「真的畫出一段」才響：炭粉用完、筆停著不動，都不會有聲音
			Sfx::pencil(d);
		}
	}
	else if(!now && drawing) {
		// 剛放開：結束這一筆，通知呼叫者來拿
		drawing = false;
		return true;
	}
	return false;
}

std::vector<Point> StrokeRecorder::take() {
	// std::move：把內容「搬」給呼叫者，不用複製一整串點；搬完之後 stroke 變成空的
	std::vector<Point> result = std::move(stroke);
	stroke.clear();
	return result;
}
