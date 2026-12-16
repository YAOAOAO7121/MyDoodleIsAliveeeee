#ifndef TERRAIN_H_INCLUDED
#define TERRAIN_H_INCLUDED

#include "../Object.h"

class Player;

/**
 * 關卡地形的父類別：地面、方塊、平台……（關卡檔讀進來的，玩家擦不掉、橡皮擦怪也擦不掉）。
 * 跟 DrawnObject 同一個模式：主角碰到會怎樣，由每種地形自己決定（多型）。
 * 外框一律是矩形 (left, top, right, bottom)。
 *
 * 敵人不靠 on_xxx() 被推來推去，而是移動「之前」先問地形：
 *   「我前腳底下有沒有東西踩？」「我前面有沒有東西擋？」——下面那幾個 static 函式就是在回答這兩個問題。
 */
class Terrain : public Object
{
public:
	Terrain(double left, double top, double right, double bottom);
	virtual ~Terrain() = default;

	virtual void on_player(Player &p) = 0;   // 主角碰到我會怎樣
	virtual bool is_solid() const = 0;       // 實心的？（會擋住側面、擋子彈）
	// 腳底在 feet_y、x 位置在 x 的東西，能不能站在我上面？
	bool supports(double x, double feet_y) const;

	double get_left() const { return left; }
	double get_top() const { return top; }
	double get_right() const { return right; }
	double get_bottom() const { return bottom; }

	// ---- 給敵人、球、紙飛機用的「問地形」工具：掃過 DC->terrain 全部 ----
	static bool any_support(double x, double feet_y);                 // 這一點底下有東西踩嗎
	static bool any_solid(double l, double t, double r, double b);    // 這個矩形有撞到實心地形嗎
	// 從 (x, from_y) 往下看，第一個踩得到的表面高度（出生、放主角用）。from_y 很小 = 最上面那一層
	static double surface_below(double x, double from_y = -1e9);

protected:
	double left, top, right, bottom;
};

#endif
