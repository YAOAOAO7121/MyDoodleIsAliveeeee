#include "PaperPlane.h"
#include "../data/DataCenter.h"
#include "../data/ImageCenter.h"
#include "../level/Level.h"
#include "../player/Player.h"
#include "../shapes/Rectangle.h"
#include "../doodle/Sketch.h"
#include "../terrain/Terrain.h"
#include "../drawn/DrawnObject.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr char BODY_PATH[] = "./assets/image/enemy/paper_plane.png";   // 機頭朝右、水平

	constexpr int    HP             = 1;      // 紙很脆，一發就下來……前提是打得到
	constexpr int    CONTACT_DAMAGE = 1;
	constexpr double HIT_W = 70, HIT_H = 26;  // 碰撞框比圖小一點：機翼尖端擦到不算

	// 亂飛
	constexpr double HOME_RANGE   = 250;      // 在 home_x 左右多遠內活動
	constexpr double CRUISE_RANGE = 85;       // 在 home_y 上下多遠內活動（一般關卡：110 ~ 280）
	constexpr double GLIDE_SPEED  = 3.0;
	constexpr double GLIDE_TURN   = 0.07;     // 每幀把速度往目標方向轉多少（越小彎越大）
	constexpr int    WP_MIN = 35, WP_MAX = 90;// 每隔 35~90 幀就換目標點，路線才捉摸不定

	// 出招
	constexpr double TRIGGER_X    = 260;      // 主角水平距離在這以內才會出招
	constexpr int    AIM_FRAMES   = 30;       // 抖 0.5 秒：給玩家看清楚、閃開的時間
	constexpr double DIVE_SPEED   = 8.0;
	constexpr double RECOVER_SPEED= 3.5;
	constexpr int    COOLDOWN     = 150;      // 拉升後 2.5 秒內不會再出招
	constexpr int    STUN_FRAMES  = 120;      // 被完美彈反：暈 2 秒，這段時間碰到主角不扣血，很好打
	constexpr double STUN_FALL    = 0.12;     // 暈的時候慢慢往下飄

	constexpr int    TRAIL_LEN    = 24;       // 軌跡記幾個點（每 2 幀一個，約 0.8 秒）
	constexpr double PI = 3.14159265358979;
}

PaperPlane::PaperPlane(double home_x, double home_y)
	: Enemy(home_x - HIT_W / 2, home_y - HIT_H / 2, HIT_W, HIT_H, HP, CONTACT_DAMAGE),
	  home_x(home_x), home_y(home_y), seed(static_cast<unsigned>(home_x + home_y * 7)) {
	body = ImageCenter::get_instance()->get(BODY_PATH);
	pick_waypoint();
}

void PaperPlane::pick_waypoint() {
	// Sketch::noise(key, salt) 回傳 -1 ~ 1，同一組 (key, salt) 永遠一樣
	// key 用「第幾個目標點」，salt 混進 seed：每架飛機、每一次的目標都不同
	++wp_count;
	const double nx = Sketch::noise(wp_count, seed);
	const double ny = Sketch::noise(wp_count, seed + 7);
	const double nt = Sketch::noise(wp_count, seed + 13);
	wp_x = std::max(50.0, std::min(home_x + nx * HOME_RANGE, DataCenter::get_instance()->world_w - 50));
	wp_y = home_y + ny * CRUISE_RANGE;
	wp_timer = WP_MIN + static_cast<int>((nt + 1) / 2 * (WP_MAX - WP_MIN));
}

void PaperPlane::steer_to(double tx, double ty, double speed, double turn) {
	// 想要的速度 = 指向目標的「單位向量」× 速率
	const double dx = tx - cx(), dy = ty - cy();
	const double len = std::hypot(dx, dy);
	if(len < 1) return;
	const double want_vx = dx / len * speed;
	const double want_vy = dy / len * speed;
	// 為什麼不直接 vx = want_vx？那樣會瞬間轉向，看起來像機器人。
	// 每幀只靠近一部分（turn），就會畫出圓滑的弧線，像紙飛機被風吹著轉彎
	vx += (want_vx - vx) * turn;
	vy += (want_vy - vy) * turn;
}

void PaperPlane::update() {
	++frame;
	tick_flash();
	if(cooldown > 0) --cooldown;
	DataCenter *DC = DataCenter::get_instance();

	switch(state) {
		case State::GLIDE: {
			if(--wp_timer <= 0 || std::hypot(wp_x - cx(), wp_y - cy()) < 30)
				pick_waypoint();
			steer_to(wp_x, wp_y, GLIDE_SPEED, GLIDE_TURN);
			vy += std::sin(frame * 0.21 + seed) * 0.25;   // 被氣流吹得上下飄

			// 出招條件：冷卻好了、主角在水平範圍內、而且在我下面
			if(cooldown == 0 && DC->player) {
				const Player &p = *DC->player;
				const double pcy = (p.top() + p.bottom()) / 2;
				if(std::fabs(p.center_x() - cx()) < TRIGGER_X && pcy > cy() + 60) {
					// 在「開始抖」的這一刻就鎖定，之後主角再怎麼跑都不改：玩家看到抖就有機會閃
					target_x = p.center_x();
					target_y = pcy;
					timer = 0;
					state = State::AIM;
				}
			}
			break;
		}
		case State::AIM: {
			vx *= 0.85;   // 煞車，停在空中
			vy *= 0.85;
			// 機頭慢慢轉向目標，讓玩家看得出它要往哪裡衝
			heading = std::atan2(target_y - cy(), target_x - cx());
			if(++timer >= AIM_FRAMES) {
				const double dx = target_x - cx(), dy = target_y - cy();
				const double len = std::max(1.0, std::hypot(dx, dy));
				vx = dx / len * DIVE_SPEED;   // 俯衝：方向固定，不再轉彎
				vy = dy / len * DIVE_SPEED;
				state = State::DIVE;
				Sfx::play_at(Sfx::Id::PLANE_DIVE, cx());   // 俯衝：「咻——」
			}
			break;
		}
		case State::DIVE: {
			// 先看有沒有撞到玩家畫的平台／牆：它替主角擋下這一擊
			if(DrawnObject *d = DrawnObject::blocker(*shape)) {
				x -= vx; y -= vy;   // 退回上一幀，不要卡在線裡面
				if(d->take_hit(cx(), cy()) == DrawnObject::Block::PARRY) {
					// 完美彈反：被彈開（反方向、往上），開始暈
					vx = -vx * 0.4;
					vy = -4;
					timer = 0;
					contact_damage = 0;   // 暈的時候撞到主角不扣血（OperationCenter 是讀 get_contact_damage()）
					state = State::STUN;
				} else {
					start_recover();      // 東西碎了，飛機也被擋下來：照撞到地面的方式拉升
				}
				break;
			}
			// 撞到實心地形（地面、方塊）、掉到畫面底（坑）或衝出世界，就拉升
			// 俯衝會穿過目標點繼續往下，所以一定會碰到其中一個
			const bool hit = Terrain::any_solid(x, y, x + w, y + h);
			if(hit || y + h >= DC->world_h || x < 0 || x + w > DC->world_w) {
				if(hit) { x -= vx; y -= vy; }   // 退回上一幀的位置，不要卡在方塊裡面
				start_recover();
			}
			break;
		}
		case State::STUN: {
			// 暈：速度慢慢歸零、往下飄、機身一直轉。撞到實心地形就停住，不要穿進地裡
			vx *= 0.95;
			vy = std::min(vy + STUN_FALL, 1.5);
			heading += 0.25;
			if(Terrain::any_solid(x + vx, y + vy, x + w + vx, y + h + vy)) vx = vy = 0;
			if(++timer >= STUN_FRAMES) {
				contact_damage = CONTACT_DAMAGE;
				start_recover();
			}
			break;
		}
		case State::RECOVER: {
			steer_to(cx() + vx * 20, home_y, RECOVER_SPEED, 0.05);
			if(cy() < home_y + CRUISE_RANGE) {   // 回到巡航高度
				cooldown = COOLDOWN;
				pick_waypoint();
				state = State::GLIDE;
			}
			break;
		}
	}

	x += vx;
	y += vy;
	x = std::max(0.0, std::min(x, DC->world_w - w));
	y = std::min(y, DC->world_h - h);
	if(state != State::AIM && state != State::STUN && std::hypot(vx, vy) > 0.3)
		heading = std::atan2(vy, vx);   // 機頭永遠朝飛行方向：atan2 把速度向量換成角度

	// 每 2 幀記一個點，超過 TRAIL_LEN 就丟掉最舊的
	if(frame % 2 == 0) {
		trail.push_back(Point(cx(), cy()));
		if(trail.size() > TRAIL_LEN) trail.erase(trail.begin());
	}
	sync_hitbox();
}

void PaperPlane::start_recover() {
	vx *= 0.5;
	vy = -RECOVER_SPEED;
	state = State::RECOVER;
}

void PaperPlane::draw() {
	// 1. 軌跡：越舊的段越淡，像你圖上飛機後面那條鉛筆線
	for(size_t i = 1; i < trail.size(); ++i) {
		const float a = 0.8f * i / trail.size();
		al_draw_line(trail[i - 1].x, trail[i - 1].y, trail[i].x, trail[i].y,
			al_map_rgba_f(0.55f * a, 0.55f * a, 0.55f * a, a), 2);   // 預乘 alpha：RGB 也乘 a
	}

	// 2. 機身。圖片的機頭朝右（角度 0）。
	//    往右飛：直接轉 heading。
	//    往左飛：如果直接轉 180°，飛機會上下顛倒；所以先左右翻面（機頭變朝左 = 180°），再只轉 heading - 180°
	const bool left = std::cos(heading) < 0;
	const int flags = left ? ALLEGRO_FLIP_HORIZONTAL : 0;
	const float angle = left ? heading - PI : heading;

	double ox = 0, oy = 0;
	if(state == State::AIM) {   // 抖：每 2 幀換一次方向，越接近出招抖越大
		const double amp = 1 + 3.0 * timer / AIM_FRAMES;
		ox = ((frame / 2) % 2 ? amp : -amp);
		oy = ((frame / 3) % 2 ? amp : -amp) * 0.5;
	}
	const ALLEGRO_COLOR tint = is_flashing() ? al_map_rgb(255, 80, 80) : al_map_rgb(255, 255, 255);
	const int bw = al_get_bitmap_width(body), bh = al_get_bitmap_height(body);
	al_draw_tinted_scaled_rotated_bitmap(body, tint,
		bw / 2.0f, bh / 2.0f, cx() + ox, cy() + oy, 1, 1, angle, flags);

	// 暈：頭上繞圈圈的三顆小星星（用小圓代替），時間快到時繞得越來越慢
	if(state == State::STUN) {
		for(int i = 0; i < 3; ++i) {
			const double a = frame * 0.15 + i * 2.0944;   // 2.0944 = 120 度：三顆平均分開
			al_draw_filled_circle(cx() + std::cos(a) * 26, cy() - 26 + std::sin(a) * 8, 3.5f, al_map_rgb(60, 60, 60));
		}
	}

	// 3. 出招預告：目標點上畫一個鉛筆 X（跟 Boss 紅筆的叉叉呼應）
	if(state == State::AIM) {
		const float s = 10;
		Sketch::line(target_x - s, target_y - s, target_x + s, target_y + s);
		Sketch::line(target_x - s, target_y + s, target_x + s, target_y - s);
	}
}
