#ifndef REDPENBOSS_H_INCLUDED
#define REDPENBOSS_H_INCLUDED

#include "Enemy.h"
#include <vector>
#include <allegro5/allegro.h>

/**
 * Boss：紅筆老師。一支巨大的紅筆，在畫面上方左右移動，輪流出兩招：
 *   打叉：在主角腳下先畫淡淡的預告，過一下子用紅筆「寫」上去，寫完就是會扣血的陷阱，幾秒後褪掉。
 *   圈圈：從筆尖朝主角丟出紅色圈圈，可以用炭粉彈打掉。
 * 血量剩一半以下進入第二階段：筆變成深紅色、移動變快、出招間隔變短、圈圈一次丟三顆。
 *
 * 紅筆護盾＋破綻（12/16）：
 *   平常身上有一層紅筆護盾：墨水彈只打 0.75 倍（不滿 1 的部分累積起來）。畫的東西（球）不受影響。
 *   （12/16 機器人實測：0.5 倍的話不會彈反的人要打快 3 分鐘，太硬；0.75 倍約 1.5 分鐘、會彈反約 20 秒）
 *   用剛畫好的平台／牆「完美彈反」圈圈打回 Boss → 扣 3 血、而且暈 3 秒：
 *   暈的時候護盾消失（墨水彈恢復全額）、不出招。像空洞騎士的 Boss：看準破綻再全力輸出。
 *
 * 第 13 步（12/21）：
 *   暈的時候被「畫的球」或 BALL 衝撞打到 → 傷害 ×2、多暈 1 秒（鼓勵玩家用前面學過的畫法，不是只按右鍵）
 *   進第二階段時「批改地板」：花 2 秒在地上的 % 地板打紅叉，打完那些地板就被劃掉變成坑（Level 負責真的拿掉地板）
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
	~RedPenBoss() override;

	void update() override;
	void draw() override;
	void on_bomb() override;             // 炸彈對 Boss 只扣一段血，不會一次擦掉
	void hurt_by(int dmg, Hit src) override;   // 紅筆護盾：墨水彈打 0.75 倍；暈的時候全額
	int score_value() const override { return 3000; }
	Sfx::Id death_sound() const override { return Sfx::Id::BOSS_DOWN; }

	// ── 倒下演出（12/21 第 14 步）──────────────────────────
	// 血歸零時先不死：慢動作 → 被鉛筆塗掉 → 「啪」斷成兩截飛出去 → 才真的死（之後 Level 蓋 100 分印章）
	void take_damage(int dmg) override;
	bool leaves_corpse() const override { return false; }   // 自己有演出，不要被 OperationCenter 再塗一次
	static constexpr int DEFEAT_SNAP = 36;                   // 塗到第幾幀斷掉
	static constexpr int DEFEAT_END  = DEFEAT_SNAP + 70;     // 第幾幀真的死（兩截都掉出畫面）
	bool is_defeated() const { return defeat >= 0; }
	int defeat_frame() const { return defeat; }

	int get_hp() const { return hp; }
	bool in_phase2() const;              // 血量剩一半以下
	bool is_stunned() const { return stun > 0; }
	int  stun_left() const { return stun; }
	static constexpr int    STUN_FRAMES = 180;   // 暈 3 秒
	static constexpr double SHIELD_MULT = 0.75;  // 護盾在的時候，墨水彈打幾成
	static constexpr int    STUN_BONUS  = 60;    // 暈的時候被畫的東西打到：多暈幾幀
	static constexpr int    FLOOR_MARK_FRAMES = 120;   // 批改地板要幾幀（這段時間就是玩家逃離的預告時間）
	// 批改地板的進度：-1 = 還沒開始（第一階段），0～1 = 打叉中，1 = 打完了（Level 看到 1 就把地板拿掉）
	double floor_mark() const;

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
	void start_defeat();
	void update_defeat();
	void draw_defeat();
	void bake_body();                    // 斷掉的那一刻：把「被塗掉的筆」畫進一張圖，之後兩截各畫一半
	void draw_shield();
	void start_stun();

	double left, right;                  // 移動範圍（筆的中心 x）
	double dir = 1;                      // 往右 = 1，往左 = -1
	int frame = 0;
	int cooldown;                        // 還要幾幀才出下一招
	bool next_is_cross = true;
	bool enraged = false;   // 進第二階段時的吼叫、換音樂已經做過了沒（只做一次）
	int stun = 0;                        // 還要暈幾幀（0 = 沒暈，護盾在）
	double carry = 0;                    // 護盾打折後不滿 1 的傷害，累積到 1 才真的扣（0.75 + 0.75 = 1.5 → 扣 1、留 0.5）
	int shield_flash = 0;                // 墨水彈打在護盾上：護盾亮一下
	int ink_blocked = 0;                 // 被護盾擋過幾發（擋了很多發還沒暈過 → 提示玩家去彈反）
	int stuns = 0;                       // 暈過幾次
	int floor_timer = -1;                // 批改地板：-1 = 還沒開始，之後每幀 +1 到 FLOOR_MARK_FRAMES
	int defeat = -1;                     // 倒下演出：-1 = 還沒倒，之後每幀 +1
	ALLEGRO_BITMAP *baked = nullptr;     // 斷成兩截用的圖（用完就刪）
	float bake_k = 1;                    // 圖是畫成幾倍大（全螢幕時放大才清楚）
	std::vector<Cross> crosses;
	std::vector<Ring> rings;
};

#endif
