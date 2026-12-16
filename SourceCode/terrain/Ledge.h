#ifndef LEDGE_H_INCLUDED
#define LEDGE_H_INCLUDED

#include "Terrain.h"

/**
 * 關卡平台（單向）：從下面可以跳上去穿過，從上面掉下來可以站。
 * 跟玩家畫的 DrawnPlatform 規則一樣，只是位置寫在關卡檔裡、擦不掉。
 */
class Ledge : public Terrain
{
public:
	static constexpr double THICKNESS = 10;   // 只是畫的厚度，碰撞只看上緣
	Ledge(double x, double y, double width);
	void on_player(Player &p) override;
	bool is_solid() const override { return false; }   // 不擋側面、不擋子彈
	void draw() override;
};

#endif
