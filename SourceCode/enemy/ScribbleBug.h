#ifndef SCRIBBLEBUG_H_INCLUDED
#define SCRIBBLEBUG_H_INCLUDED

#include "Enemy.h"
#include <allegro5/allegro.h>

/**
 * 塗鴉蟲：在 [left, right] 之間來回巡邏，碰到主角會扣血。
 */
class ScribbleBug : public Enemy
{
public:
	// x：出生的左上角 x；left / right：巡邏範圍的左右邊界
	// from_y：從這個高度往下找表面站上去（字元地圖用；關鍵字格式不給，就站最上面那一層）
	ScribbleBug(double x, double left, double right, double from_y = -1e9);
	void update() override;
	void draw() override;
	void hit_wall(double wall_left, double wall_right) override;
	bool can_launch() const override { return true; }   // 會被彈簧彈飛

private:
	ALLEGRO_BITMAP *body;      // 圖片由 ImageCenter 擁有，這裡只是借用，不用 destroy
	ALLEGRO_BITMAP *anger;
	double left, right;
	int dir = 1;               // 1 往右，-1 往左
	int frame = 0;             // 累計幀數，用來做抖動和怒氣符號的彈跳
};

#endif