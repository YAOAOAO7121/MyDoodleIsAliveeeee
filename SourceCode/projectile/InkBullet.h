#ifndef INKBULLET_H_INCLUDED
#define INKBULLET_H_INCLUDED

#include "../Object.h"
#include <vector>

// 子彈的種類：每種體型射出來的都不一樣（12/14 加入）
enum class ShotKind {
	NORMAL,   // NORMAL：一般直線彈
	LANCE,    // TALL：又快又細的長槍，可以穿過好幾隻敵人
	SPREAD,   // LONG：一次三發，散開成扇形，射程短
	BOUNCE,   // BALL：受重力影響的炭粉球，碰到地面會彈起來
	HOMING,   // COMPLEX：會轉彎追最近的敵人（傷害 2）
};

/**
 * 主角射出的炭粉彈。繼承 Object：draw() 是共同介面，shape（圓形）是碰撞範圍。
 *
 * 五種子彈為什麼還是「一個類別 + ShotKind」，不像敵人分成五個子類別？
 * OperationCenter 對每一顆子彈做的事完全一樣（更新、碰敵人、移除），
 * 不一樣的只有 update() 裡「怎麼移動」的那幾行，和「打中後還能不能繼續飛」。
 * 跟道具 Item 是同一個判斷：差別小就用 enum + switch，差別大（像敵人）才值得分成子類別。
 */
class InkBullet : public Object
{
public:
	// (x, y) 出發點；(dir_x, dir_y) 必須是長度為 1 的方向向量；damage 打中敵人扣幾滴血
	InkBullet(double x, double y, double dir_x, double dir_y, int damage = 1, ShotKind kind = ShotKind::NORMAL);
	void update();
	void draw() override;

	bool is_alive() const { return alive; }
	void kill() { alive = false; }
	int get_damage() const { return damage; }
	double get_vx() const { return vx; }   // 打中時墨水往哪個方向噴（12/21）
	double get_vy() const { return vy; }
	ShotKind get_kind() const { return kind; }

	// 穿透用：同一顆子彈不能打同一隻敵人兩次（用敵人的編號記，不記指標：敵人死掉被刪掉後，指標就不能用了）
	bool can_hit(int enemy_id) const;
	void on_hit(int enemy_id);           // 打中了：記下來；穿透次數用完就消失
	bool handles_terrain() const { return kind == ShotKind::BOUNCE; }   // 彈跳球自己處理地形（碰到不消失）

private:
	void bounce_on_terrain(double prev_x, double prev_y);
	void steer_to_enemy();

	ShotKind kind;
	double x, y;
	double vx, vy;
	double radius;
	bool alive = true;
	int damage;
	int pierce_left;                     // 還能再穿過幾隻（0 = 打中就消失）
	int bounces_left = 0;                // 彈跳球：還能彈幾次
	int life;                            // 還能飛幾幀（射程）
	std::vector<int> hit_ids;            // 已經打過的敵人
	int frame = 0;
};

#endif
