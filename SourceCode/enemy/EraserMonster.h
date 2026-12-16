#ifndef ERASERMONSTER_H_INCLUDED
#define ERASERMONSTER_H_INCLUDED

#include "Enemy.h"
#include <vector>
#include <allegro5/allegro.h>

class DrawnObject;
class Shape;

/**
 * 橡皮擦怪：平常在 [left, right] 之間巡邏；
 * 前方一段距離內看到玩家畫的東西，就加速衝過去，貼上去搓一下把它擦掉，邊擦邊掉橡皮屑。
 * 牆擋不住它（不覆寫 hit_wall），因為牆也是畫出來的，照樣擦掉。
 */
class EraserMonster : public Enemy
{
public:
	// x：出生的左上角 x；left / right：巡邏範圍的左右邊界
	// from_y：從這個高度往下找表面站上去（字元地圖用；關鍵字格式不給，就站最上面那一層）
	EraserMonster(double x, double left, double right, double from_y = -1e9);
	void update() override;
	void draw() override;
	bool can_launch() const override { return true; }   // 會被彈簧彈飛

private:
	// 三種狀態：每幀重新判斷一次，不記住「目標是誰」
	enum class State { PATROL, CHARGE, ERASE };

	// 橡皮屑：純粹是畫面效果，不參與任何碰撞，所以由橡皮擦怪自己管
	struct Crumb {
		double x, y, vx, vy;
		float angle, spin;
		int life;              // 還剩幾幀
	};

	DrawnObject *find_drawn(const Shape &area) const;   // 找一個跟 area 重疊、還活著的畫出物件
	void spawn_crumbs(int n);
	void update_crumbs();

	ALLEGRO_BITMAP *body;      // 圖片由 ImageCenter 擁有，這裡只是借用，不用 destroy
	ALLEGRO_BITMAP *crumb_img;
	double left, right;
	int dir = 1;               // 1 往右，-1 往左
	int frame = 0;
	State state = State::PATROL;
	int erase_timer = 0;       // 已經搓了幾幀
	std::vector<Crumb> crumbs;
};

#endif
