#ifndef DRAWNWALL_H_INCLUDED
#define DRAWNWALL_H_INCLUDED

#include "DrawnObject.h"

/**
 * 畫出來的牆：實心的。主角從側面撞到會被推回去、從上面掉下來可以站在牆頂；
 * 敵人撞到會回頭。
 */
class DrawnWall : public DrawnObject
{
public:
	explicit DrawnWall(const std::vector<Point> &stroke);
	void on_player(Player &p) override;
	void on_enemy(Enemy &e) override;
	bool can_block() const override { return true; }   // 可以擋一擊
private:
	double wall_left, wall_right;   // 實際的碰撞寬度（線太細的話會加寬）
};

#endif