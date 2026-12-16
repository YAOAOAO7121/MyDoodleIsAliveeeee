#ifndef REDPEN_H_INCLUDED
#define REDPEN_H_INCLUDED

#include <allegro5/allegro.h>

/**
 * 紅筆：老師批改用的紅色筆畫，可以「只畫出一部分」，所以能做成一筆一筆寫上去的動畫。
 * 所有函式的 t 都是進度：0 = 還沒下筆，1 = 寫完。呼叫的人每幀把 t 往上加，就會看到筆在動。
 * 第 3 關背景的批改先用，之後 Boss 紅筆老師在地上畫叉叉也用同一套。
 */
namespace RedPen {
	ALLEGRO_COLOR color();

	// 一筆：從 (x0, y0) 寫到 (x1, y1)，只畫出前面 t 的部分。
	// 筆畫中間粗、頭尾細（下筆和提筆比較輕），而且微微彎曲，看起來才像手寫，不像尺畫的直線
	void stroke(float x0, float y0, float x1, float y1, float t, float width);

	// 打叉：先畫左上 → 右下，再畫右上 → 左下。前半段時間畫第一筆，後半段畫第二筆
	void cross(float cx, float cy, float size, float t);

	// 圈圈：從左上開始順時針畫一圈，最後多畫一點點，讓頭尾交疊（手畫的圈很少剛好接起來）
	void circle(float cx, float cy, float r, float t);
}

#endif
