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

	// ── 特殊地形（12/21）──────────────────────────
	// 下面這些都有「預設答案」，一般的方塊、平台不用管；特殊地形（Special.h）才覆寫。
	// 好處：OperationCenter、敵人、道具只要問「你是地板嗎？擋子彈嗎？」，不用知道對方是哪一種地形
	virtual bool is_floor() const { return true; }               // 上面能不能站。禁畫區、開關是「貼在紙上的」，站不上去
	virtual bool blocks_bullets() const { return is_solid(); }   // 擋不擋墨水彈（考卷夾縫：主角擋、子彈不擋）
	virtual bool forbids_drawing() const { return false; }       // 禁畫區：這裡面不能畫東西
	virtual void warn() {}                                       // 禁畫區：筆伸進來了，亮一下警告
	virtual bool erasable() const { return false; }              // Boss 第二階段會劃掉的地板
	// 有東西撞上來：是什麼東西撞的（Impact），由地形自己決定要不要理它。
	// 回傳 true = 我被打穿了（草稿牆碎掉），撞過來的東西可以繼續前進，不用反彈
	enum class Impact { SHOT, HEAVY_SHOT, BALL, BOWLING, DASH, THROWN_ENEMY };
	virtual bool on_impact(Impact what) { (void)what; return false; }
	virtual void on_signal(int group) { (void)group; }          // 開關被按下：同一組（group）的閘門要打開
	virtual void tick() {}                                       // 每幀（OperationCenter 呼叫）：動畫、冷卻倒數
	// 從場上拿掉：碎掉的草稿牆、打開的閘門、被劃掉的地板。
	// 不是馬上從清單刪掉（別人可能正在走訪清單），而是先做記號，大家都跳過它，OperationCenter 最後才統一刪
	void remove() { removed = true; }
	bool is_removed() const { return removed; }
	bool overlaps(double l, double t, double r, double b) const {   // 跟這個矩形有重疊嗎（貼著邊不算）
		return l < right && r > left && t < bottom && b > top;
	}

	double get_left() const { return left; }
	double get_top() const { return top; }
	double get_right() const { return right; }
	double get_bottom() const { return bottom; }

	// ---- 給敵人、球、紙飛機用的「問地形」工具：掃過 DC->terrain 全部 ----
	static bool any_support(double x, double feet_y);                 // 這一點底下有東西踩嗎
	static bool any_solid(double l, double t, double r, double b);    // 這個矩形有撞到實心地形嗎
	// 從 (x, from_y) 往下看，第一個踩得到的表面高度（出生、放主角用）。from_y 很小 = 最上面那一層
	static double surface_below(double x, double from_y = -1e9);
	static void signal(int group);                        // 通知全部地形：第 group 組的開關被按了
	static Terrain *no_draw_at(double x, double y);       // (x, y) 在哪個禁畫區裡？不在就回傳 nullptr

protected:
	double left, top, right, bottom;
	bool removed = false;
};

#endif
