#ifndef ITEM_H_INCLUDED
#define ITEM_H_INCLUDED

#include "../Object.h"
#include <memory>
#include <optional>
#include <random>

// 三種道具：炭粉罐（補炭粉）、立可白（補血）、橡皮擦炸彈（擦掉畫面上的小怪）
enum class ItemType { CHARCOAL, WHITEOUT, BOMB };

/**
 * 道具：敵人被打倒時有機率掉出來，主角碰到就撿起來。
 *
 * 為什麼只用「一個類別 + enum」，不像敵人那樣分成好幾個子類別？
 * 三種道具「彈出來 → 掉到地上 → 上下浮動 → 被撿 / 過一陣子消失」完全一樣，
 * 不一樣的只有撿到時的效果，那只是 apply() 裡 switch 的一兩行。
 * 敵人是每一種「怎麼動」都完全不同，才值得用繼承（多型）。
 */
class Item : public Object
{
public:
	static constexpr double SIZE = 28;   // 碰撞框邊長

	Item(ItemType type, double cx, double cy);   // (cx, cy)：從哪裡掉出來（通常是敵人的中心）
	// 浮空道具（12/21，地圖字元 C）：吊在半空、不會掉、不會消失；被吃掉後過 REGROW 幀再長出來。
	// 用途：放在很寬的坑上面，炭粉不夠一次畫完整座橋 → 畫一段、跳上去吃、在空中接著畫下一段
	static constexpr int REGROW = 240;   // 4 秒
	static std::unique_ptr<Item> floating(ItemType type, double cx, double cy);
	void update();                       // 彈起、落下、停在地形上、計算壽命
	void draw() override;
	void apply();                        // 被主角撿到：產生效果並標記死亡
	bool is_alive() const { return alive; }
	bool can_pick() const { return alive && regrow == 0; }   // 浮空道具長回來之前撿不到
	bool is_floating() const { return floats; }
	ItemType get_type() const { return type; }
	bool is_landed() const { return landed; }

	// 敵人死掉時擲骰：要不要掉？掉哪一種？不掉就回傳空的 optional。
	// 亂數產生器由呼叫的人傳進來：遊戲裡用真的亂數，測試時可以固定種子，結果才重現得出來
	static std::optional<ItemType> roll_drop(std::mt19937 &rng);

private:
	ItemType type;
	double x, y;                         // 碰撞框左上角
	double vy;                           // 垂直速度（往下為正）
	bool landed = false;
	bool alive = true;
	int life;                            // 還剩幾幀就消失
	int frame = 0;                       // 浮動動畫用
	bool floats = false;                 // 浮空道具（C）
	int regrow = 0;                      // 浮空道具被吃掉後，還要幾幀才長回來（0 = 在這裡可以撿）
};

#endif
