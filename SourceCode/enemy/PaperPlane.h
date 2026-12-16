#ifndef PAPERPLANE_H_INCLUDED
#define PAPERPLANE_H_INCLUDED

#include "Enemy.h"
#include <vector>
#include <allegro5/allegro.h>
#include "../shapes/Point.h"

/**
 * 紙飛機：在空中亂飛（不停換目標點、轉彎、上下飄），很難瞄準。
 * 主角走到它下方附近，它就停在空中抖一下、鎖定主角「當下」的位置，然後直線俯衝。
 * 撞到地面後拉升回空中，冷卻一段時間再出招。會飛，所以不覆寫 hit_wall，牆擋不住它。
 * （12/15）俯衝時撞到畫的平台／牆：那個東西碎掉、飛機拉升；剛畫好的（完美彈反）→ 不會碎，飛機被彈開暈眩。
 */
class PaperPlane : public Enemy
{
public:
	// (home_x, home_y)：它在哪一帶活動（左右 ± 250、上下 ± 85 的範圍裡亂飛）
	// home_y 不給 = 195，也就是一般關卡地面（y=500）上方的天空
	explicit PaperPlane(double home_x, double home_y = 195);
	void update() override;
	void draw() override;

private:
	enum class State { GLIDE, AIM, DIVE, RECOVER, STUN };

	double cx() const { return x + w / 2; }
	double cy() const { return y + h / 2; }
	void pick_waypoint();                    // 在活動範圍裡隨機挑下一個要飛去的點
	void steer_to(double tx, double ty, double speed, double turn);   // 慢慢把速度轉向目標
	void start_recover();                    // 俯衝結束（撞到地、撞到畫的東西）：拉升

	ALLEGRO_BITMAP *body;                    // 由 ImageCenter 擁有，這裡只借用
	double home_x, home_y;
	unsigned seed;                           // 每架飛機亂飛的路線不一樣
	State state = State::GLIDE;
	double vx = 0, vy = 0;
	double heading = 3.14159;                // 機頭朝向（弧度）；停下來時保留上一次的方向
	double wp_x = 0, wp_y = 0;               // 亂飛的目標點
	int wp_count = 0;                        // 挑過幾個目標點（亂數的 key）
	int wp_timer = 0;                        // 這個目標點飛多久了
	double target_x = 0, target_y = 0;       // 俯衝要撞的點（AIM 開始時鎖定）
	int timer = 0;                           // AIM 抖了幾幀
	int cooldown = 0;                        // 還要等幾幀才能再出招
	int frame = 0;
	std::vector<Point> trail;                // 最近幾個位置，畫成鉛筆軌跡
};

#endif
