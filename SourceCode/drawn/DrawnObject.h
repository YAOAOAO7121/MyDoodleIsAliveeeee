#ifndef DRAWNOBJECT_H_INCLUDED
#define DRAWNOBJECT_H_INCLUDED

#include <vector>
#include "../Object.h"
#include "../shapes/Point.h"

class Player;
class Enemy;
class Shape;

/**
 * 玩家在關卡中畫出來、變成真的東西：平台、牆、彈跳球、彈簧的父類別。
 * 外觀 = 玩家畫的那一筆（世界座標，鉛筆風格、會抖動）；碰撞 = 包住它的矩形。
 */
class DrawnObject : public Object
{
public:
	explicit DrawnObject(const std::vector<Point> &stroke);
	virtual ~DrawnObject() = default;

	virtual void update() {}                 // 預設不會動；會動的子類別（彈跳球）再覆寫
	virtual void on_player(Player &p) = 0;   // 主角碰到我會怎樣：每種物件自己決定（多型）
	virtual void on_enemy(Enemy &) {}        // 敵人碰到我會怎樣：預設什麼都不做，牆和球再覆寫
    void draw() override;                    // 預設：把那一筆用鉛筆畫出來

	bool is_alive() const { return alive; }
	void kill() { alive = false; }           // 之後橡皮擦怪擦掉時呼叫

	// ── 擋一擊碎裂＋完美彈反（12/15）──────────────────────────
	// 平台和牆可以替主角擋下一次攻擊（紙飛機俯衝、Boss 的圈圈），擋完就碎。
	// 但如果是「剛畫好 PARRY_FRAMES 幀之內」被打到 = 看準時機才畫 → 完美彈反：不會碎，攻擊被彈回去。
	enum class Block { PARRY, BREAK };
	static constexpr int PARRY_FRAMES = 12;  // 0.2 秒

	void tick() { ++age; }                   // 每幀 +1（OperationCenter 呼叫；不放進 update，因為子類別會覆寫 update）
	virtual bool can_block() const { return false; }   // 能不能擋攻擊：平台、牆覆寫成 true
	bool is_fresh() const { return age <= PARRY_FRAMES; }
	Block take_hit(double hit_x, double hit_y);   // 被攻擊打到：回傳彈反還是碎掉（碎掉會自己噴碎片、標記死亡）
	void draw_parry_hint() const;            // 彈反時間內：在線條外面描一圈淡藍色，讓玩家看得出「現在擋得到」
	// 剛畫好的那一下（12/21）：一團金色的光沿著筆跡跑一遍，像墨水「活過來」。BIRTH_FRAMES 幀跑完
	static constexpr int BIRTH_FRAMES = 16;
	void draw_birth() const;
	// 畫的東西現在跟「畫下去的位置」差多少（會滾的球覆寫：光要跟著球走）
	virtual Point birth_offset() const { return Point(0, 0); }
	// 找一個跟 area 重疊、能擋攻擊的畫出物件（沒有就回傳 nullptr）。敵人那邊只要呼叫這個，不用自己走訪清單
	static DrawnObject *blocker(const Shape &area);
	// 辨識文字要不要換掉（例如球依大小變成 MARBLE / BOWLING）；nullptr = 用原本的
	virtual const char *label() const { return nullptr; }

protected:
	std::vector<Point> stroke;               // 世界座標的點
	double left, top, right, bottom;         // 外框
	double mean_y;                           // 所有點的平均高度
	bool alive = true;
	int age = 0;                             // 畫好之後過了幾幀
};

#endif