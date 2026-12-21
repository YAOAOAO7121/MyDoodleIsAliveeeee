#ifndef DRAWNBALL_H_INCLUDED
#define DRAWNBALL_H_INCLUDED

#include "DrawnObject.h"
#include <vector>

/**
 * 畫出來的彈跳球：往「畫的位置相對於主角」的方向彈出去，會受重力、在地上反彈、邊滾邊轉。
 * （12/15）依畫的大小分三種（數值表在 DrawnBall.cpp 的 SPECS）：
 *   彈珠 MARBLE（小）：飛很快、很會彈，傷害 1，打中敵人會彈開、可以連打 3 隻
 *   普通 BALL（中）：跟以前一樣，傷害 2，砸中就消失
 *   保齡球 BOWLING（大）：慢、幾乎不彈、貼地滾，傷害 3，一路輾過所有敵人（穿透）
 */
class DrawnBall : public DrawnObject
{
public:
	explicit DrawnBall(const std::vector<Point> &stroke, double player_center_x);
	void update() override;
	void on_player(Player &) override {}      // 主角碰到球不會怎樣
	void on_enemy(Enemy &e) override;
	void draw() override;
	const char *label() const override;

	enum class Kind { MARBLE, NORMAL, BOWLING };
	void hit_terrain_side();               // 12/21：水平方向撞到地形（反彈／撞碎草稿牆／按開關）
	Point birth_offset() const override { return Point(dx, dy); }   // 剛畫好的光要跟著滾動的球走
	static Kind kind_for(double radius);   // 半徑 → 種類（門檻在 DrawnBall.cpp）
	Kind get_kind() const { return kind; }
private:
	double cx0, cy0;          // 畫的時候的中心（stroke 的點是相對於這裡畫的）
	double dx = 0, dy = 0;    // 球目前從原位移動了多少
	double vx, vy;
	double radius;
	double angle = 0;         // 滾動角度
	int life;                 // 還剩幾幀
	Kind kind;
	int hits_left;            // 還能打幾隻（彈珠 3、普通 1、保齡球很多）
	std::vector<int> hit_ids; // 打過誰（敵人編號）：同一隻不會被同一顆球打兩次
};

#endif