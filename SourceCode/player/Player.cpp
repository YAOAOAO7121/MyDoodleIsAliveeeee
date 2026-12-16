#include "Player.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../shapes/Rectangle.h"
#include "../projectile/InkBullet.h"
#include "../level/Level.h"
#include "../terrain/Terrain.h"
#include "../doodle/Sketch.h"
#include "../devtools/Debug.h"
#include "../render/Render.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>

namespace {
	constexpr double GRAVITY    = 0.6;    // 每幀往下的速度增加多少
	constexpr double MAX_FALL   = 15.0;   // 下墜速度上限

	// 五種攻擊型態：每種體型的子彈、每次花多少炭粉、兩次之間隔幾幀（60 幀 = 1 秒）
	struct ShotStyle { ShotKind kind; double cost; int interval; };
	const ShotStyle SHOT_STYLES[] = {   // 順序跟 DoodleType 一樣：TALL, LONG, BALL, COMPLEX, NORMAL
		{ ShotKind::LANCE,  8.0, 20 },   // TALL：穿透長槍，射得慢但一次可以穿好幾隻
		{ ShotKind::SPREAD, 9.0, 22 },   // LONG：一次三發散射（9 = 三發的總價）
		{ ShotKind::BOUNCE, 6.0, 16 },   // BALL：會彈跳的炭粉球
		{ ShotKind::HOMING, 6.0, 16 },   // COMPLEX：會追敵人（傷害 2 來自能力表）
		{ ShotKind::NORMAL, 5.0, 12 },   // NORMAL：一般連射，1 秒 5 發
	};
	// 每種攻擊的聲音（順序一樣）：長槍「咻～」、散射三連發、彈跳球「啵」、追蹤彈「嗚哇嗚哇」
	const Sfx::Id SHOT_SOUNDS[] = {
		Sfx::Id::SHOOT_LANCE, Sfx::Id::SHOOT_SPREAD, Sfx::Id::SHOOT_BOUNCE, Sfx::Id::SHOOT_HOMING, Sfx::Id::SHOOT_NORMAL,
	};
	constexpr double SPREAD_ANGLE = 0.22;    // 散射：左右兩發各偏幾弧度（約 13 度）
	constexpr double MUZZLE_MIN_H = 14;      // 子彈至少從腳底往上這麼高的地方射出：畫得很扁的角色（一條橫線）
	                                         // 身體中心幾乎貼地，子彈一出生就碰到地面被刪掉，等於射不出來
	constexpr int    EMPTY_PUFF_INTERVAL = 30;   // 炭粉不夠時，每 0.5 秒冒一次煙（不然按著右鍵會一直冒）

	// 動畫
	constexpr int    RECOIL_FRAMES = 6;      // 射擊後座幾幀
	constexpr double RECOIL_DIST   = 4;      // 後座最多退幾 px
	constexpr int    HURT_FRAMES   = 18;     // 受傷抖幾幀
	constexpr int    DEATH_FRAMES  = 75;     // 被擦掉要幾幀（1.25 秒）
	constexpr int    IDLE_START    = 180;    // 站著不動 3 秒後開始待機動作
	constexpr double PRINT_STEP    = 26;     // 每走幾 px 留一個腳印
	constexpr double AIR_TILT      = 0.12;   // 空中依水平速度傾斜，最多幾弧度
	constexpr double INK_REGEN      = 0.08;  // 每幀自動回復多少墨水（約 21 秒從 0 回滿）
	constexpr int    REGEN_DELAY    = 45;    // 最後一次射擊後，要停手 0.75 秒才開始回復

	constexpr int    INVINCIBLE_FRAMES = 60;  // 受傷後無敵 1 秒
	constexpr int    DROP_FRAMES       = 10;  // 按 S 往下穿平台的有效時間（其實第 1 幀就已經穿過去了，多留幾幀保險）
	constexpr double HURT_BOUNCE       = 6.0; // 受傷時往上彈一下的速度
	constexpr double SPAWN_X           = 100;

	constexpr double LEG_LEN       = 16;     // NORMAL 型的腳長
	constexpr int    LAND_FRAMES   = 8;      // 落地壓扁持續幾幀
	constexpr int    BANNER_FRAMES = 180;    // 類型名稱顯示 3 秒

}

Player::Player(std::shared_ptr<Doodle> d) {
	set_body(std::move(d));
	respawn();
}

void Player::set_body(std::shared_ptr<Doodle> d) {
	doodle = std::move(d);
	// 辨識形狀 → 查能力表
	type = ShapeClassifier::classify(doodle->get_strokes());
	traits = &ShapeClassifier::traits_of(type);
	leg_len = (type == DoodleType::NORMAL) ? LEG_LEN : 0;
	// 碰撞框的大小跟著身體走：換了身體就要換一個新的框
	shape = std::make_unique<Rectangle>(0.0, 0.0, body_w(), total_h());
}

void Player::change_body(std::shared_ptr<Doodle> d) {
	// 1. 先記住「腳底中央」在哪：新身體的高矮胖瘦都不一樣，
	//    以腳底中央為基準放回去，才不會換完陷進地板或懸在半空
	//    上一幀的腳底（prev_bottom）也要記住，理由見最後一步
	const double cx = center_x(), feet = bottom(), prev_feet = prev_bottom();
	set_body(std::move(d));

	// 2. 數值：血量照舊（但不能超過新身體的上限），炭粉補滿。
	//    不呼叫 respawn()：respawn 會把主角傳回起點、血量也補滿，換裝不應該順便補血
	hp = std::min(hp, traits->hp_max);
	ink = INK_MAX;
	regen_delay = shoot_cooldown = 0;
	walk_phase = roll_angle = 0;
	land_squash = 0;
	banner = BANNER_FRAMES;   // 跟開局一樣，顯示新身體的名稱和能力

	// 3. 放回原處；新身體比較寬的話，不能超出世界右邊
	DataCenter *DC = DataCenter::get_instance();
	const double half = body_w() / 2;
	place_at(std::max(half, std::min(cx, DC->world_w - half)), feet);

	// 4. 「上一幀的腳底」也要跟著新身體換算。地形靠它判斷主角是從哪一面撞進來的（看上一幀）：
	//    prev_bottom = prev_y + 身高。如果只換了身高、prev_y 沒換，新身體比較高的話，
	//    上一幀的腳底就會「算出來」在地板裡面 → 地形以為是從側面撞進來，把主角推到地面的邊邊去
	prev_y = prev_feet - total_h();
}

void Player::refill_charcoal(double amount) {
	ink = std::min(ink + amount, INK_MAX);
}

void Player::heal(int amount) {
	// 上限看「現在這個體型」：換裝成 TALL（4 血）之後，就算撿再多立可白也只能到 4
	hp = std::min(hp + amount, traits->hp_max);
}

void Player::respawn() {
	// 出生點：畫面左側，腳踩在地面上；其他狀態全部回到初始值
	x = SPAWN_X;
	y = Level::GROUND_Y - total_h();
	vx = vy = 0;
	on_ground = false;
	facing_left = false;
	ink = INK_MAX;
	shoot_cooldown = 0;
	regen_delay = 0;
	hp = traits->hp_max;
	invincible = 0;
	walk_phase = roll_angle = 0;
	land_squash = 0;
	banner = BANNER_FRAMES;
	dying = recoil = hurt_shake = idle = 0;
	fx.clear();
	sync_hitbox();
}

void Player::update() {
	DataCenter *DC = DataCenter::get_instance();
	++frame;
	prev_y = y;   // 記住這一幀移動「之前」的位置
	// 死亡動畫播放中：不能動、不受重力，只更新特效（橡皮擦屑）
	if(dying > 0) {
		++dying;
		update_effects();
		return;
	}
	if(Debug::infinite_ink()) ink = INK_MAX;

	// 1. 水平：每幀依「現在按著哪些鍵」重新決定速度，放開就停
	vx = 0;
	if(DC->key_state[ALLEGRO_KEY_A]) vx -= traits->move_speed;
	if(DC->key_state[ALLEGRO_KEY_D]) vx += traits->move_speed;
	if(vx < 0) facing_left = true;
	else if(vx > 0) facing_left = false;   // vx == 0 時保持原本的朝向

	// 2. 跳躍：只有站在地上才能跳，否則按住 W 會在空中一直往上飛
	if(DC->key_state[ALLEGRO_KEY_W] && on_ground) {
		vy = -traits->jump_speed;
		Sfx::play(Sfx::Id::JUMP, Sfx::body_pitch(type));   // 高個子跳起來聲音低、圓球聲音高
		// 起跳：腳下噴一點鉛筆灰
		for(int i = 0; i < 4; ++i)
			add_fx(FxKind::DUST, center_x() + (i - 1.5) * 8, bottom(), (i - 1.5) * 0.6, -0.4, 18, 4);
	}
	// 2b. 往下穿平台：站著的時候按 S，記住「腳下這一層」的高度，接下來這層單向平台不會接住主角。
	//     只記高度、不記是哪一塊平台：地圖的 = 和自己畫的平台用同一個規則；底下別層的平台高度不同，照樣接得住
	//     站在實心方塊上按 S 不會怎樣：方塊不問這個（實心的本來就不能穿）
	else if(DC->key_state[ALLEGRO_KEY_S] && on_ground) {
		drop_timer = DROP_FRAMES;
		drop_from = bottom();
	}
	if(drop_timer > 0) --drop_timer;

	// 3. 重力：速度每幀往下加一點，形成拋物線；設上限避免掉太快穿過地面
	vy = std::min(vy + GRAVITY, MAX_FALL);

	// 4. 依速度移動
	x += vx;
	y += vy;

	// 5. 先假設在空中。站在哪裡不再由 Player 自己判斷，而是交給地形：
	//    OperationCenter 稍後會讓每塊地形檢查主角，踩到了就呼叫 land_on()，把 on_ground 改回 true
	//    （地面也只是地形的一種，這樣地面、高台、平台用的是同一套規則，坑也自然就掉得下去）
	const bool was_on_ground = on_ground;
	on_ground = false;

	// 6. 左右不能走出世界（世界比畫面寬，鏡頭會跟著捲動）
	x = std::max(0.0, std::min(x, DC->world_w - body_w()));

	sync_hitbox();

	// 7. 墨水回復 + 射擊
	// 停手一段時間才開始回復：邊射邊回的話，墨水幾乎用不完
	if(regen_delay > 0) --regen_delay;
	else ink = std::min(ink + INK_REGEN, INK_MAX);
	if(shoot_cooldown > 0) --shoot_cooldown;
	try_shoot();

	// 8. 計時器倒數
	if(invincible > 0) --invincible;
	if(land_squash > 0) --land_squash;
	if(banner > 0) --banner;

	// 9. 動畫狀態：有在走才推進走路循環；球型依移動距離滾動
	// on_ground 現在要等地形判斷完才知道，所以這裡用「上一幀是不是站著」
	if(vx != 0 && was_on_ground) walk_phase += 0.25;
	// 滾動：走了多遠，就轉「距離 ÷ 半徑」弧度，球看起來才是真的在地上滾，不會打滑
	roll_angle += vx / (body_w() / 2);

	// 10. 腳印：在地上走，每走一段就在腳下留一個淡淡的印子（左右交替）
	if(vx != 0 && was_on_ground) {
		walk_dist += std::fabs(vx);
		if(walk_dist >= PRINT_STEP) {
			walk_dist = 0;
			left_foot = !left_foot;
			const double off = (type == DoodleType::BALL) ? 0 : (left_foot ? -6 : 6);   // 球是滾的：一條痕跡，不分左右腳
			add_fx(FxKind::PRINT, center_x() + off, bottom() - 1, 0, 0, 120, 4);
		}
	}
	// 11. 待機：沒走、沒跳、沒射擊就累積；一動就歸零
	const bool still = (vx == 0 && was_on_ground && !DC->mouse_state[2]);
	idle = still ? idle + 1 : 0;
	if(recoil > 0) --recoil;
	if(hurt_shake > 0) --hurt_shake;
	update_effects();
}

void Player::add_fx(FxKind kind, double fx_x, double fx_y, double fx_vx, double fx_vy, int life, double size) {
	if(fx.size() > 200) return;   // 保險：特效不會無限增加
	fx.push_back({ kind, fx_x, fx_y, fx_vx, fx_vy, life, life, size });
}

void Player::update_effects() {
	for(Fx &f : fx) {
		f.x += f.vx;
		f.y += f.vy;
		if(f.kind == FxKind::SPARK || f.kind == FxKind::CRUMB) f.vy += 0.3;   // 炭粉屑、橡皮擦屑會往下掉
		if(f.kind == FxKind::SMOKE) f.size += 0.15;                            // 煙越飄越大
		--f.life;
	}
	fx.erase(std::remove_if(fx.begin(), fx.end(), [](const Fx &f) { return f.life <= 0; }), fx.end());
	// 死亡動畫：橡皮擦經過的地方掉屑屑
	if(dying > 0 && dying < DEATH_FRAMES && dying % 3 == 0) {
		const double t = static_cast<double>(dying) / DEATH_FRAMES;
		const double ey = y + total_h() * t;
		add_fx(FxKind::CRUMB, x + body_w() * ((dying * 37) % 100) / 100.0, ey, ((dying % 5) - 2) * 0.5, -1.5, 40, 3);
	}
}

bool Player::death_finished() const {
	return dying >= DEATH_FRAMES;
}

void Player::land_on(double surface) {
	if(vy > 4) {
		land_squash = LAND_FRAMES;   // 掉得夠快才有落地壓扁，輕輕碰到就不要
		if(vy > 8) Sfx::play(Sfx::Id::LAND, Sfx::body_pitch(type));   // 從高處掉下來才「咚」：每次跳都響會很吵
		// 落地噴灰：往左右兩邊噴，掉得越快噴越多
		const int n = std::min(8, static_cast<int>(vy / 2));
		for(int i = 0; i < n; ++i) {
			const double side = (i % 2 == 0) ? -1 : 1;
			add_fx(FxKind::DUST, center_x() + side * body_w() * 0.3, surface, side * (0.8 + i * 0.25), -0.5 - (i % 3) * 0.3, 20, 3 + i % 3);
		}
	}
	y = surface - total_h();
	vy = 0;
	on_ground = true;
	sync_hitbox();
}

void Player::push_out_x(double new_left) {
	x = new_left;
	sync_hitbox();
}

void Player::hit_ceiling(double ceiling) {
	y = ceiling;
	vy = 0;   // 撞頭後直接開始往下掉，不會黏在天花板上
	sync_hitbox();
}

void Player::place_at(double cx, double feet_y) {
	x = cx - body_w() / 2;
	y = feet_y - total_h();
	prev_y = y;   // 瞬間移動：沒有「從哪裡過來」，上一幀就當作已經在這裡
	vx = vy = 0;
	sync_hitbox();
}

void Player::return_to(double cx, double feet_y) {
	// 掉坑的懲罰：扣 1 血（不管是不是在無敵時間），然後回到檢查點，給一段無敵時間
	if(!Debug::god()) hp = std::max(0, hp - 1);
	Sfx::play(Sfx::Id::FALL_PIT);
	if(hp <= 0 && dying == 0) {           // 掉坑把最後一滴血扣光：一樣播被擦掉的動畫
		dying = 1;
		Sfx::play(Sfx::Id::PLAYER_DEATH);
	}
	place_at(cx, feet_y);
	invincible = INVINCIBLE_FRAMES;
}

void Player::bounce(double speed) {
	vy = -speed;
	on_ground = false;
}

bool Player::spend_charcoal(double amount) {
	if(ink < amount) return false;   // 先檢查……
	ink -= amount;                   // ……再修改
	regen_delay = REGEN_DELAY;       // 畫東西跟射擊一樣，會暫停回復
	return true;
}

void Player::take_damage(int dmg) {
	// 無敵中或已經死了就不再扣血；否則碰著敵人的每一幀都會扣，一瞬間就死光
	if(invincible > 0 || is_dead() || Debug::god())
		return;
	hp = std::max(0, hp - dmg);
	invincible = INVINCIBLE_FRAMES;
	vy = -HURT_BOUNCE;   // 往上彈一下，讓玩家「感覺」到被打
	hurt_shake = HURT_FRAMES;
	for(int i = 0; i < 6; ++i)   // 被打到：身上噴出幾點炭粉
		add_fx(FxKind::SPARK, center_x(), y + body_h() / 2, std::cos(i * 1.05) * 2.5, std::sin(i * 1.05) * 2.5 - 1, 20, 2.5);
	if(hp <= 0) {
		dying = 1;       // 開始播被擦掉的動畫
		vx = vy = 0;
		Sfx::play(Sfx::Id::PLAYER_DEATH);
	} else {
		Sfx::play(Sfx::Id::PLAYER_HURT);
	}
}

void Player::try_shoot() {
	DataCenter *DC = DataCenter::get_instance();
	const ShotStyle &style = SHOT_STYLES[static_cast<int>(type)];
	// 三個條件都成立才射：按著右鍵（Allegro 的 2 號按鍵）、冷卻結束、墨水夠
	if(!DC->mouse_state[2] || shoot_cooldown > 0)
		return;
	if(ink < style.cost) {
		// 炭粉不夠：頭上冒一小團灰煙，讓玩家知道「沒彈藥了」，而不是什麼都沒發生
		add_fx(FxKind::SMOKE, center_x(), y - 4, 0, -0.6, 40, 5);
		Sfx::play(Sfx::Id::INK_EMPTY);
		shoot_cooldown = EMPTY_PUFF_INTERVAL;
		return;
	}

	// 從角色中心指向游標的向量
	const double cx = x + body_w() / 2.0;
	const double cy = muzzle_y();
	// 滑鼠是「螢幕座標」，主角是「世界座標」：加上鏡頭位置才能放在同一個座標系相減
	const double dx = (DC->mouse.x + DC->camera_x) - cx;
	const double dy = (DC->mouse.y + DC->camera_y) - cy;
	const double len = std::sqrt(dx * dx + dy * dy);
	if(len < 1) return;   // 游標就在角色正中心，沒有方向可言

	// 正規化：除以長度，變成長度 1 的方向。子彈速度才不會因為游標遠近而改變
	fire(dx / len, dy / len);

	ink -= style.cost;
	shoot_cooldown = style.interval;
	regen_delay = REGEN_DELAY;
}

double Player::muzzle_y() const {
	return std::min(y + body_h() / 2.0, bottom() - MUZZLE_MIN_H);
}

void Player::fire(double ux, double uy) {
	DataCenter *DC = DataCenter::get_instance();
	const ShotKind kind = SHOT_STYLES[static_cast<int>(type)].kind;
	const double cx = x + body_w() / 2.0, cy = muzzle_y();
	const int dmg = traits->bullet_damage;
	if(kind == ShotKind::SPREAD) {
		// 散射：中間一發瞄準游標，左右各偏 SPREAD_ANGLE。旋轉一個向量：(x cos a - y sin a, x sin a + y cos a)
		for(int i = -1; i <= 1; ++i) {
			const double a = i * SPREAD_ANGLE, c = std::cos(a), s = std::sin(a);
			DC->ink_bullets.push_back(std::make_unique<InkBullet>(cx, cy, ux * c - uy * s, ux * s + uy * c, dmg, kind));
		}
	} else {
		DC->ink_bullets.push_back(std::make_unique<InkBullet>(cx, cy, ux, uy, dmg, kind));
	}
	Sfx::play(SHOT_SOUNDS[static_cast<int>(type)]);
	// 動畫：身體往反方向頓一下（後座），出口噴幾點炭粉
	recoil = RECOIL_FRAMES;
	recoil_x = -ux;
	recoil_y = -uy;
	const double mx = cx + ux * body_w() * 0.5, my = cy + uy * body_h() * 0.4;   // 大約在身體邊緣
	for(int i = 0; i < 5; ++i) {
		const double spread = (i - 2) * 0.35;
		const double c = std::cos(spread), s = std::sin(spread);
		const double sp = 1.5 + (i % 3);
		add_fx(FxKind::SPARK, mx, my, (ux * c - uy * s) * sp, (ux * s + uy * c) * sp, 12, 2);
	}
	// 射擊時面向游標那一邊
	if(ux < 0) facing_left = true;
	else if(ux > 0) facing_left = false;
}

void Player::sync_hitbox() {
	shape->update_center_x(x + body_w() / 2.0);
	shape->update_center_y(y + total_h() / 2.0);
}

void Player::draw_legs() {
	// 兩隻腳從身體底部伸出來，左右腳的擺動角度相反（相差半個週期）
	const double swing = (vx != 0 && on_ground) ? std::sin(walk_phase) * 0.5 : 0;
	const double hip_y = y + body_h() - 3;
	const double hips[2] = { x + body_w() * 0.35, x + body_w() * 0.65 };
	// 腳也用鉛筆風格畫：每隻腳是一筆三個點（髖、膝、腳），交給 Doodle::draw_strokes 一起抖動
	Strokes legs;
	for(int i = 0; i < 2; ++i) {
		const double a = (i == 0) ? swing : -swing;   // 角度 0 = 正下方
		const double fx = hips[i] + std::sin(a) * leg_len, fy = hip_y + std::cos(a) * leg_len;
		legs.push_back({ Point(hips[i], hip_y),
		                 Point((hips[i] + fx) / 2, (hip_y + fy) / 2),
		                 Point(fx, fy) });
	}
	Doodle::draw_strokes(legs, 0, 0, Sketch::seed());
}

void Player::draw() {
	draw_effects(true);              // 腳印在最下面
	if(dying > 0) {
		draw_death();
	} else if(!(invincible > 0 && (invincible / 4) % 2 == 0)) {   // 無敵時閃爍：每 4 幀換一次「畫 / 不畫」
		draw_body();
	}
	draw_effects(false);             // 灰塵、炭粉、煙在身體上面
}

void Player::draw_body() {
	const bool moving = (vx != 0 && on_ground);

	// --- 共通：呼吸、跳躍拉長、落地壓扁 ---
	// 縮放的軸心放在「腳底中央」，壓扁時腳才會一直貼著地面，而不是整隻往中間縮
	double sx = 1, sy = 1;
	sy += std::sin(frame * 0.08) * 0.03;                       // 待機呼吸
	if(!on_ground) {                                           // 空中：往上衝時拉長，往下掉時恢復
		const double stretch = std::max(-0.15, std::min(-vy * 0.015, 0.2));
		sy += stretch;  sx -= stretch * 0.5;
	}
	if(land_squash > 0) {                                      // 落地：壓扁再彈回來
		const double k = 0.2 * land_squash / LAND_FRAMES;
		sy -= k;  sx += k;
	}

	double angle = 0;
	double ox = 0, oy = 0;   // 額外的位移
	int flip = facing_left ? ALLEGRO_FLIP_HORIZONTAL : 0;

	// --- 12/14 加的動畫 ---
	// 空中：依水平速度往前傾（往右跑就往右倒一點），比直直的上下更像在「跳」
	if(!on_ground && type != DoodleType::BALL)
		angle += std::max(-1.0, std::min(vx / traits->move_speed, 1.0)) * AIR_TILT;
	// 射擊後座：往射擊的反方向退一點，越來越回來
	if(recoil > 0) {
		const double t = static_cast<double>(recoil) / RECOIL_FRAMES;
		ox += recoil_x * RECOIL_DIST * t;
		oy += recoil_y * RECOIL_DIST * t * 0.5;
		sx += 0.06 * t;  sy -= 0.06 * t;   // 順便壓扁一點，像被反作用力推了一下
	}
	// 受傷：左右快速抖動，越抖越小
	if(hurt_shake > 0) {
		const double k = static_cast<double>(hurt_shake) / HURT_FRAMES;
		ox += ((hurt_shake / 2) % 2 == 0 ? 4 : -4) * k;
		sx += 0.12 * k;  sy -= 0.12 * k;
	}
	// 待機：站久了，每 5 秒做一輪「往另一邊看 → 轉回來 → 伸懶腰」
	if(idle > IDLE_START) {
		const int p = (idle - IDLE_START) % 300;
		if(p < 50) flip = facing_left ? 0 : ALLEGRO_FLIP_HORIZONTAL;      // 往另一邊看
		else if(p >= 110 && p < 170) {                                     // 伸懶腰：慢慢拉高再放回來
			const double k = std::sin((p - 110) / 60.0 * 3.14159265);
			sy += 0.14 * k;  sx -= 0.06 * k;
		}
	}

	// --- 依類型的動畫 ---
	switch(type) {
		case DoodleType::TALL:      // 企鵝走路：左右搖擺
			if(moving) angle = std::sin(walk_phase) * 0.12;
			break;
		case DoodleType::LONG:      // 毛毛蟲：橫向伸縮，縮的時候變高
			if(moving) { const double k = std::sin(walk_phase) * 0.15; sx += k; sy -= k * 0.6; }
			break;
		case DoodleType::COMPLEX:   // 線條很多、很不安分：每 4 幀換一個小小的抖動位置
			ox = ((frame / 4) % 3 - 1) * 1.5;
			oy = ((frame / 4 + 1) % 3 - 1) * 1.0;
			break;
		case DoodleType::NORMAL:    // 走路時身體上下彈跳
			if(moving) oy = -std::fabs(std::sin(walk_phase)) * 3;
			break;
		case DoodleType::BALL:
			break;
	}

	// 鉛筆線抖動：依幀數輪流使用烘焙好的幾個姿勢
	ALLEGRO_BITMAP *bmp = doodle->get_bitmap(Sketch::seed());
	if(type == DoodleType::BALL) {
		// 球：以圖片中心旋轉（滾動），落地壓扁一樣以腳底為軸心
		const double r = body_h() / 2;
		// 烘焙圖是 BAKE 倍大：軸心（圖片上的像素位置）乘 BAKE，縮放除 BAKE，畫出來的大小就跟以前一樣
		const double B = Doodle::BAKE;
		al_draw_scaled_rotated_bitmap(bmp, body_w() / 2 * B, body_h() / 2 * B,
			x + body_w() / 2, y + body_h() - r * sy, sx / B, sy / B, roll_angle, 0);
	} else {
		if(type == DoodleType::NORMAL) draw_legs();   // 先畫腳，身體蓋在上面
		const double B = Doodle::BAKE;
		al_draw_scaled_rotated_bitmap(bmp, body_w() / 2 * B, body_h() * B,
			x + body_w() / 2 + ox, y + body_h() + oy, sx / B, sy / B, angle, flip);
	}
}

void Player::draw_effects(bool under) {
	for(const Fx &f : fx) {
		if((f.kind == FxKind::PRINT) != under) continue;   // 腳印畫在身體下面，其他畫在上面
		const float a = static_cast<float>(f.life) / f.max_life;   // 剩下的壽命比例 = 透明度
		switch(f.kind) {
			case FxKind::DUST:    // 鉛筆灰：淡淡的空心小圈
				al_draw_circle(f.x, f.y, f.size * (1.5f - a * 0.5f), al_map_rgba_f(0.45f * a, 0.45f * a, 0.45f * a, a), 1.5f);
				break;
			case FxKind::SPARK:   // 炭粉點
				al_draw_filled_circle(f.x, f.y, f.size, al_map_rgba_f(0.15f * a, 0.15f * a, 0.15f * a, a));
				break;
			case FxKind::SMOKE:   // 灰煙：越來越大、越來越淡
				al_draw_filled_circle(f.x, f.y, f.size, al_map_rgba_f(0.6f * a * 0.6f, 0.6f * a * 0.6f, 0.6f * a * 0.6f, a * 0.6f));
				al_draw_circle(f.x, f.y, f.size, al_map_rgba_f(0.4f * a, 0.4f * a, 0.4f * a, a), 1.2f);
				break;
			case FxKind::PRINT:   // 腳印：小小的扁橢圓
				al_draw_filled_ellipse(f.x, f.y, f.size, f.size * 0.45, al_map_rgba_f(0.3f * a * 0.5f, 0.3f * a * 0.5f, 0.3f * a * 0.5f, a * 0.5f));
				break;
			case FxKind::CRUMB:   // 橡皮擦屑：粉紅色小塊
				al_draw_filled_rectangle(f.x - f.size / 2, f.y - f.size / 2, f.x + f.size / 2, f.y + f.size / 2,
				                         al_map_rgba_f(0.95f * a, 0.62f * a, 0.67f * a, a));
				break;
		}
	}
}

void Player::draw_death() {
	DataCenter *DC = DataCenter::get_instance();
	// 橡皮擦從頭頂往下擦：擦過的地方（上面）就不畫了，只畫「還沒被擦到」的下半部
	const double t = std::min(1.0, static_cast<double>(dying) / DEATH_FRAMES);
	const double line = y + total_h() * t;
	// 裁切用的是 backbuffer 的像素座標，不吃鏡頭的變換：交給 Render::clip_world 換算（跟 SwapEffect 一樣）
	int cx0, cy0, cw, ch;
	al_get_clipping_rectangle(&cx0, &cy0, &cw, &ch);
	const double bottom_y = y + total_h() + 20;
	if(bottom_y > line) {
		Render::clip_world(DC->camera_x, line, DC->window_width, bottom_y - line);
		draw_body();
		al_set_clipping_rectangle(cx0, cy0, cw, ch);   // 還原原本的裁切（存的就是像素，直接放回去）
	}
	if(t >= 1) return;
	// 橡皮擦本人：粉紅色，一邊往下一邊左右搓
	const double ex = center_x() + std::sin(dying * 0.6) * body_w() * 0.35;
	const float w = 34, h = 18;
	al_draw_filled_rounded_rectangle(ex - w / 2, line - h, ex + w / 2, line, 4, 4, al_map_rgb(244, 160, 172));
	al_draw_filled_rectangle(ex - w / 2, line - h, ex - w / 2 + 12, line, al_map_rgb(70, 110, 190));   // 藍色紙套
	Sketch::rect(ex - w / 2, line - h, w, h);
}

void Player::draw_hud() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();

	// 炭粉條：鉛筆框 + 斜線陰影表示剩下多少（跟畫角色畫面同樣的樣式）
	const float bx = 20, by = 20, bw = 200, bh = 16;
	Sketch::hatch(bx, by, bw * (ink / INK_MAX), bh);
	Sketch::rect(bx, by, bw, bh);

	// 血量：一排鉛筆圓圈，塗滿 = 還有的血，空心 = 已經扣掉的
	for(int i = 0; i < traits->hp_max; ++i) {
		const float cx = bx + 8 + i * 24, cy = by + bh + 20;
		if(i < hp) Sketch::scribble_dot(cx, cy, 8);
		else       Sketch::circle(cx, cy, 8);
	}

	// 類型名稱：關卡開始時顯示 3 秒，最後 1 秒淡出
	if(banner > 0) {
		const float alpha = std::min(1.0f, banner / 60.0f);
		ALLEGRO_COLOR t = al_map_rgba_f(0.16f * alpha, 0.16f * alpha, 0.16f * alpha, alpha);
		char title[64];
		std::snprintf(title, sizeof(title), "Your doodle is: %s", traits->name);
		Sketch::text(FC->caviar_dreams[FontSize::LARGE], t,
			DC->window_width / 2.0, 120, ALLEGRO_ALIGN_CENTRE, title);
		Sketch::text(FC->courier_new[FontSize::MEDIUM], t,
			DC->window_width / 2.0, 170, ALLEGRO_ALIGN_CENTRE, traits->desc);
	}
}
