#ifndef OPERATIONCENTER_H_INCLUDED
#define OPERATIONCENTER_H_INCLUDED

#include <random>

/**
 * @brief Class that defines functions for all object operations.
 * @details Object self-update, draw, and object-to-object interact functions are defined here.
 */
class OperationCenter
{
public:
	static OperationCenter *get_instance() {
		static OperationCenter OC;
		return &OC;
	}
	/**
	 * @brief Highest level update function.
	 * @details Calls all other update functions.
	 */
	void update();
	/**
	 * @brief Highest level draw function.
	 * @details Calls all other draw functions.
	 */
	void draw();
	void clear_level();                    // 清空場上所有子彈和敵人（重新開始時用）
private:
	OperationCenter() {}
private:
	void _update_terrain();                // 地形：把主角推回正確位置、擋掉撞到實心地形的子彈
	void _update_ink_bullets();            // 移動所有墨水彈
	void _update_enemies();                // 每個敵人執行自己的行為
	void _update_bullet_enemy();           // 墨水彈打中敵人
	void _update_player_enemy();           // 主角碰到敵人
	void _update_drawn();                  // 畫出來的物件：自己動，再跟主角互動
	void _update_items();                  // 道具：掉落、主角碰到就撿起來
	void _remove_dead();                   // 統一移除死掉的東西；死掉的敵人在這裡擲骰掉道具
	void _draw_bomb_flash();               // 撿到炸彈：整個畫面閃一下白光

	std::mt19937 rng{ std::random_device{}() };   // 掉落用的亂數：每次開遊戲都不一樣
	int bomb_flash = 0;                    // 白光還剩幾幀
};

#endif