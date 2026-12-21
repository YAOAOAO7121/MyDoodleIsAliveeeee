#ifndef BLOCK_H_INCLUDED
#define BLOCK_H_INCLUDED

#include "Terrain.h"

/**
 * 實心方塊：上面可以站、側面會擋、從下面撞到會撞頭。
 * 地面、高台、高牆、隧道頂都是它——地面就是「沒有坑的那幾段」各自一個很寬的方塊。
 */
class Block : public Terrain
{
public:
	// 畫法：BOX = 鉛筆框 + 斜線；GROUND = 地面線 + 斜線陰影 + 坑邊撕破的紙；
	// HIDDEN = 不畫（字元地圖的碰撞用：外觀由 Level 一格一格畫，才不會在方塊接縫畫出框線）
	enum class Style { BOX, GROUND, HIDDEN };
	Block(double left, double top, double right, double bottom, Style style = Style::BOX);
	void on_player(Player &p) override;
	bool is_solid() const override { return true; }
	void draw() override;
	// Boss 房的 % 地板（12/21）：外表、碰撞跟一般方塊一模一樣，只是第二階段會被紅筆劃掉
	void make_erasable() { can_erase = true; }
	bool erasable() const override { return can_erase; }
private:
	Style style;
	bool can_erase = false;
};

#endif
