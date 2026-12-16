#ifndef REDPENBOSS_H_INCLUDED
#define REDPENBOSS_H_INCLUDED

#include "Enemy.h"
#include <vector>

/**
 * Boss：紅筆老師。一支巨大的紅筆，在畫面上方左右移動，輪流出兩招：
 *   打叉：在主角腳下先畫淡淡的預告，過一下子用紅筆「寫」上去，寫完就是會扣血的陷阱，幾秒後褪掉。
 *   圈圈：從筆尖朝主角丟出紅色圈圈，可以用炭粉彈打掉。
 * 血量剩一半以下進入第二階段：筆變成深紅色、移動變快、出招間隔變短、圈圈一次丟三顆。
 *
 * 為什麼繼承 Enemy？炭粉彈打中扣血、受傷閃爍、死掉後被 OperationCenter 移除，這些全部可以直接沿用，
 * Boss 只要寫「自己怎麼動、怎麼出招」。
 * 叉叉陷阱和圈圈彈是 Boss「放出來的東西」，Boss 死了它們也跟著消失，所以由 Boss 自己管理（存在 Boss 裡面），
 * 不放進 DataCenter：這樣 Boss 被移除的那一刻，它們也自動一起被清掉，不會留下沒人管的陷阱。
 */
class RedPenBoss : public Enemy
{
public:
	// 在 left ~ right 之間左右移動（世界座標 x）
	RedPenBoss(double left, double right);

	void update() override;
	void draw() override;
	void on_bomb() override;             // 炸彈對 Boss 只扣一段血，不會一次擦掉
	int score_value() const override { return 3000; }
	Sfx::Id death_sound() const override { return Sfx::Id::BOSS_DOWN; }

	int get_hp() const { return hp; }
	bool in_phase2() const;              // 血量剩一半以下

private:
	// 打叉陷阱：age 從 0 開始數，依序經過「預告 → 寫上去 → 有傷害 → 褪掉」
	struct Cross { double x, ground; int age = 0; };
	// 圈圈彈：直線飛，打到主角、被炭粉彈打中、飛出世界就消失
	// reflected：被畫的平台／牆「完美彈反」回來的圈圈，改成追著 Boss 飛，打到 Boss 扣血、不會傷到主角
	struct Ring { double x, y, vx, vy; bool alive = true; int age = 0; bool reflected = false; };

	void move();
	void attack();                       // 時間到了就出下一招（兩招輪流）
	void throw_rings();
	void update_crosses();
	void update_rings();
	void update_reflected(Ring &r);      // 彈回來的圈圈：追著 Boss 飛
	void draw_body();
	void draw_hp_bar();

	double left, right;                  // 移動範圍（筆的中心 x）
	double dir = 1;                      // 往右 = 1，往左 = -1
	int frame = 0;
	int cooldown;                        // 還要幾幀才出下一招
	bool next_is_cross = true;
	bool enraged = false;   // 進第二階段時的吼叫、換音樂已經做過了沒（只做一次）
	std::vector<Cross> crosses;
	std::vector<Ring> rings;
};

#endif
