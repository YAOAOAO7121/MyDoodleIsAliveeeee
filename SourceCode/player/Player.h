#ifndef PLAYER_H_INCLUDED
#define PLAYER_H_INCLUDED

#include <memory>
#include <vector>
#include "../Object.h"
#include "../doodle/Doodle.h"
#include "../doodle/ShapeClassifier.h"

/**
 * 玩家操控的主角：外觀是玩家畫的 Doodle，負責移動、跳躍、重力、射擊、血量。
 * 塗鴉的形狀類型（ShapeClassifier）決定它的能力值和動畫。
 * 繼承 Object：draw() 是共同介面，shape 是碰撞框。
 */
class Player : public Object
{
public:
	static constexpr double INK_MAX  = 100;   // 關卡中的墨水上限

	// shared_ptr：同一隻角色，收藏（Roster）和 Player 都拿著，兩邊都放手才會刪掉。
	// 傳 unique_ptr 進來也可以：unique_ptr 會自動「升級」成 shared_ptr
	explicit Player(std::shared_ptr<Doodle> doodle);
	void update();
	void draw() override;
	void draw_hud();                    // 畫墨水條、血量、類型名稱（之後會搬到專門的 HUD 類別）

	void take_damage(int dmg);          // 無敵時間內不會再受傷
	bool is_dead() const { return hp <= 0; }
	// 血歸零後會先播「被橡皮擦擦掉」的動畫，播完 Game 才切到 GAME_OVER
	bool death_finished() const;
	void respawn();                     // 回到出生點，血量、炭粉補滿
	bool spend_charcoal(double amount); // 炭粉夠就扣掉並回傳 true；不夠就不扣，回傳 false
	void refill_charcoal(double amount);// 撿到炭粉罐：補炭粉，最多到 INK_MAX
	void heal(int amount);              // 撿到立可白：補血，最多到這個體型的血量上限

	// 換裝站：換成另一隻角色。腳底位置不變，血量保留（超過新身體的上限就降到上限），炭粉補滿
	void change_body(std::shared_ptr<Doodle> new_doodle);
	const Doodle *get_doodle() const { return doodle.get(); }   // 只借看，不分享所有權
	int get_hp() const { return hp; }
	double get_ink() const { return ink; }
	DoodleType get_type() const { return type; }   // 考卷夾縫要問：你是不是扁扁的 LONG

	// BALL 衝撞（12/21）：全速往同一個方向滾 0.8 秒，就變成衝撞狀態（更快、撞飛敵人、撞碎草稿牆）
	bool is_dashing() const { return dashing; }
	int dash_dir() const { return dash_side; }      // 往哪邊衝：1 右、-1 左
	double dash_charge_ratio() const;               // 蓄力到哪了（0～1，畫面效果、測試用）
	void dash_bump();                               // 衝撞撞到撞不飛的東西（紙飛機、Boss）：停下來、往上彈一下

	// 給平台、彈簧這類物件用的介面
	double left() const   { return x; }
	double top() const    { return y; }
	double width() const  { return body_w(); }
	double center_x() const { return x + body_w() / 2; }	
	double right() const  { return x + body_w(); }
	double bottom() const { return y + total_h(); }
	double prev_bottom() const { return prev_y + total_h(); }   // 上一幀的腳底
	double prev_top() const { return prev_y; }                  // 上一幀的頭頂（判斷「從下面撞上來」）
	double get_vy() const { return vy; }
	void land_on(double surface);       // 站到某個表面上
	void push_out_x(double new_left);   // 被牆擋住：把左緣移到指定位置
	void hit_ceiling(double ceiling);   // 往上跳撞到方塊底部：頭頂貼著它，往上的速度歸零
	void place_at(double cx, double feet_y);     // 把主角放到某處：身體中心在 cx、腳底在 feet_y
	void return_to(double cx, double feet_y);    // 掉進坑：扣 1 血、回到檢查點（血量、炭粉保留）
	void bounce(double speed);          // 被彈簧彈起來
	// 按 S 往下穿單向平台：高度剛好是「按下 S 時腳下那一層」的單向平台，這幾幀不讓主角站上去。
	// 只問「這個高度要不要讓我穿過」，所以 Ledge 和 DrawnPlatform 不用知道 S 鍵的事
	bool drops_through(double surface) const { return drop_timer > 0 && surface > drop_from - 1 && surface < drop_from + 1; }

private:
	void sync_hitbox();                 // 把碰撞框移到目前位置
	void try_shoot();                   // 按著右鍵、冷卻結束、墨水夠，才射出一發
	void draw_legs();                   // NORMAL 型：畫出會擺動的火柴腳
	void fire(double dir_x, double dir_y);   // 依體型射出不同的子彈（五種攻擊型態）
	double muzzle_y() const;            // 子彈從哪個高度射出（瞄準和發射都用它，不會一邊改了另一邊忘了）
	void update_effects();              // 特效粒子、腳印、待機
	void update_dash(bool grounded);    // BALL 衝撞：蓄力、開始、結束（在決定水平速度之後呼叫）
	void end_dash();
	void draw_effects(bool under);      // under = true 畫腳印（在身體下面），false 畫其他（在身體上面）
	void draw_death();                  // 被橡皮擦擦掉的動畫
	void draw_body();                   // 畫身體本身（含呼吸、走路、跳躍、後座、受傷、待機的變形）

	// 特效粒子：主角自己的小特效（灰塵、炭粉噴濺、冒煙、腳印），只是好看，不會碰撞
	enum class FxKind { DUST, SPARK, SMOKE, PRINT, CRUMB };
	struct Fx { FxKind kind; double x, y, vx, vy; int life, max_life; double size; };
	std::vector<Fx> fx;
	void add_fx(FxKind kind, double x, double y, double vx, double vy, int life, double size);
	double body_w() const { return doodle->get_width(); }
	double body_h() const { return doodle->get_height(); }
	double total_h() const { return body_h() + leg_len; }   // 含腳的高度，碰撞和站地面都用它

	std::shared_ptr<Doodle> doodle;     // 外觀：玩家畫的圖（跟角色收藏共同擁有）
	void set_body(std::shared_ptr<Doodle> d);   // 建構子和 change_body 共用：換外觀 → 重新辨識形狀、查能力表
	DoodleType type;                    // 辨識出來的形狀類型
	const DoodleTraits *traits;         // 這個類型的能力值（指向能力表裡的一筆）
	double leg_len = 0;                 // 只有 NORMAL 型有腳

	double x = 0, y = 0;                // 角色的左上角座標
	double vx = 0, vy = 0;              // 速度（px / 幀），vy 往下為正
	double prev_y = 0;                  // 上一幀的 y：判斷「是從上面掉下來的」要用
	bool on_ground = false;
	int coyote = 0;                     // 土狼時間還剩幾幀（離開地面後還能跳）
	int jump_buffer = 0;                // 跳躍緩衝還剩幾幀（剛按下 W）
	bool jump_cut_ready = false;        // 這次是自己跳的、還沒放開 W：放開就跳低
	int drop_timer = 0;                 // 往下穿平台：還剩幾幀有效
	int dash_charge = 0;                // BALL 衝撞：往同一個方向滾了幾幀
	int dash_side = 0;                  // 正在往哪邊滾（0 = 沒在滾）
	bool dashing = false;               // 衝撞中
	double drop_from = 0;               // 往下穿的是哪個高度的平台（按 S 時的腳底）
	bool facing_left = false;

	double ink = INK_MAX;               // 目前墨水
	int shoot_cooldown = 0;             // 還要等幾幀才能再射
	int regen_delay = 0;                // 射擊後還要等幾幀，墨水才開始回復

	int hp = 0;
	int invincible = 0;                 // 受傷後還有幾幀無敵

	// 動畫用
	int frame = 0;                      // 累計幀數：呼吸、抖動
	double walk_phase = 0;              // 走路循環：腳擺動、搖擺、伸縮
	double roll_angle = 0;              // BALL 型的滾動角度
	int land_squash = 0;                // 剛落地還要壓扁幾幀
	int recoil = 0;                     // 射擊後座：還剩幾幀
	double recoil_x = 0, recoil_y = 0;  // 後座的方向（跟射擊方向相反）
	int hurt_shake = 0;                 // 受傷抖動：還剩幾幀
	int idle = 0;                       // 站著不動幾幀了（待機動畫用）
	double walk_dist = 0;               // 走了多遠（每走一段留一個腳印）
	bool left_foot = false;             // 腳印左右交替
	int dying = 0;                      // 死亡動畫：0 = 還活著，之後每幀 +1
	int banner = 0;                     // 類型名稱還要顯示幾幀
};

#endif
