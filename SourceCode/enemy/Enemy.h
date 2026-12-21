#ifndef ENEMY_H_INCLUDED
#define ENEMY_H_INCLUDED

#include "../Object.h"
#include "../audio/Sfx.h"

/**
 * 所有敵人的父類別：血量、受傷、碰撞框這些「大家都有的」放這裡。
 * 每種敵人「怎麼動」不一樣，所以 update() 是純虛擬函式，交給子類別實作。
 */
class Enemy : public Object
{
public:
	// (x, y) 左上角；(w, h) 大小
	Enemy(double x, double y, double w, double h, int hp, int contact_damage);
	virtual ~Enemy() = default;

	virtual void update() = 0;          // 每種敵人自己的行為（多型）

	// 扣血、受傷閃爍；血量歸零就標記死亡。
	// 12/21 改成 virtual：Boss 要覆寫成「血歸零先不死，播完倒下演出才死」
	virtual void take_damage(int dmg);
	// 撞到玩家畫的牆：預設不理會（例如會飛的敵人），會走路的敵人再覆寫
	virtual void hit_wall(double wall_left, double wall_right) { (void)wall_left; (void)wall_right; }	
	// 被橡皮擦炸彈波及：小怪直接被擦掉（扣掉剩下的全部血量）。
	// 寫成 virtual 是為了 Boss：它會覆寫成「只扣一段血」，炸彈的程式不用知道對象是不是 Boss
	virtual void on_bomb() { take_damage(hp); }
	bool is_alive() const { return alive; }
	int get_contact_damage() const { return contact_damage; }
	int get_id() const { return id; }   // 每隻敵人一個不重複的編號（穿透子彈用來記「打過誰」）
	// 打倒它得幾分：小怪一律 100，Boss 覆寫成比較多
	virtual int score_value() const { return 100; }
	// 倒下的聲音（12/15）：小怪「啪」一聲揉掉，Boss 覆寫成又長又慘的那個。
	// 跟 score_value() 一樣的道理：OperationCenter 只管「播這隻的倒下聲」，不用 if 判斷是不是 Boss
	virtual Sfx::Id death_sound() const { return Sfx::Id::ENEMY_DOWN; }

	// 被什麼打到（12/16）：墨水彈、還是玩家畫的東西。一般敵人兩種都一樣直接扣血；
	// Boss 覆寫它：紅筆護盾只擋得住墨水，擋不住畫的東西（跟 on_bomb() 同一招：呼叫的人不用知道是不是 Boss）
	// DASH（12/21）：BALL 衝撞直接撞上去，跟畫的東西一樣算「實打實的撞擊」
	enum class Hit { INK, DRAWN, DASH };
	virtual void hurt_by(int dmg, Hit src) { (void)src; take_damage(dmg); }

	// ── 被彈簧彈飛（12/15）──────────────────────────
	// 會走路的敵人（塗鴉蟲、橡皮擦怪）踩到畫的彈簧會被彈到空中，受重力落下，可能直接掉進坑。
	// 會飛的（紙飛機）和 Boss 不會被彈：預設 false，走路的敵人覆寫成 true
	virtual bool can_launch() const { return false; }
	void launch(double vx, double vy);  // 彈起來：設定速度、進入空中狀態
	bool is_airborne() const { return airborne; }

	// ── 倒下的演出（12/21）──────────────────────────
	// 小怪死掉後不是馬上消失：先被鉛筆亂塗幾筆、再碎成紙屑（OperationCenter 負責）。
	// Boss 有自己的倒下演出（斷成兩截），覆寫成 false
	virtual bool leaves_corpse() const { return true; }
	double get_x() const { return x; }
	double get_y() const { return y; }
	double get_w() const { return w; }
	double get_h() const { return h; }

protected:
	void die() { alive = false; }       // 子類別自己決定「現在才真的死」（Boss 演完倒下動畫）
	void sync_hitbox();                 // 把碰撞框移到目前位置（子類別移動後呼叫）
	// 走路的敵人移動前先問：往 dir 方向走到 nx，前腳底下有地可踩、前面沒有實心地形擋住嗎？
	bool can_step_to(double nx, int dir) const;
	// 出生時站到表面上：從 from_y 往下找第一個表面（不給 from_y 就是這一直線上最上面那一層）
	void stand_on_terrain(double from_y = -1e9);
	// 在空中的話：套重力、移動、落地。回傳 true = 這一幀還在空中（或剛掉進坑死掉），
	// 子類別的 update() 就不要再做走路的事，直接 return
	bool update_airborne();
	float air_angle() const { return air_spin; }   // 空中翻滾的角度：子類別畫圖時加上去
	bool is_flashing() const { return hit_flash > 0; }
	void tick_flash() { if(hit_flash > 0) --hit_flash; }

	double x, y, w, h;
	int id;
	int hp;
	int contact_damage;                 // 主角碰到它會扣幾滴血

private:
	bool alive = true;
	int hit_flash = 0;                  // 受傷後還要閃幾幀
	bool airborne = false;
	double air_vx = 0, air_vy = 0;
	float air_spin = 0;
};

#endif