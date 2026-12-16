#ifndef FIELDDRAWER_H_INCLUDED
#define FIELDDRAWER_H_INCLUDED

#include <memory>
#include <vector>
#include "StrokeRecorder.h"
#include "ShapeClassifier.h"
#include "../drawn/DrawnObject.h"

/**
 * 關卡中的畫筆：在 LEVEL 狀態按住左鍵畫一筆，花的是主角的炭粉。
 * 座標用「世界座標」（滑鼠 + 鏡頭位置），畫出來的東西才會留在關卡裡、跟著背景捲動。
 * 畫完的一筆交給 ShapeClassifier 辨識；目前先在原地跳出辨識結果的文字，之後會變成真的物件。
 */
class FieldDrawer
{
public:
	void update();    // LEVEL 中每幀呼叫
	void draw();      // 畫出正在畫的那一筆和辨識文字（要在鏡頭變換下呼叫）
	void reset();     // 重新開始一關時清掉

private:
	// 辨識結果的浮動文字：出現在筆畫中央，往上飄、慢慢淡出
	struct Label {
		const char *text;
		double x, y;
		int timer;        // 還剩幾幀
	};
	
	static std::unique_ptr<DrawnObject> make_drawn(StrokeShape shape, const std::vector<Point> &stroke);
	StrokeRecorder recorder;
	std::vector<Label> labels;
};

#endif