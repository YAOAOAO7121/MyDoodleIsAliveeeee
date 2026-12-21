#include "RedPenBoss.h"
#include "../render/Render.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../player/Player.h"
#include "../projectile/InkBullet.h"
#include "../terrain/Terrain.h"
#include "../effect/RedPen.h"
#include "../doodle/Sketch.h"
#include "../drawn/DrawnObject.h"
#include "../shapes/Circle.h"
#include "../audio/Sfx.h"
#include "../audio/Music.h"
#include "../effect/Burst.h"
#include "../effect/Juice.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>

namespace {
	constexpr int    MAX_HP         = 36;     // 普通體型一發扣 1，大約要打中 36 發
	constexpr int    CONTACT_DAMAGE = 1;
	constexpr double BODY_W = 44, BODY_H = 180;   // 碰撞框 = 筆身 + 筆尖
	constexpr double HOVER_Y = 40;            // 筆的頂端離世界上緣多遠
	constexpr int    BOMB_DAMAGE = 6;         // 橡皮擦炸彈對 Boss 扣多少（大約 1/6）

	// 移動與出招：{ 第一階段, 第二階段 }
	constexpr double SPEED[2]    = { 1.6, 2.8 };
	constexpr int    INTERVAL[2] = { 110, 70 };   // 兩招之間隔幾幀
	constexpr int    FIRST_WAIT  = 90;            // 開場先等 1.5 秒，讓玩家看清楚 Boss

	// 打叉：預告 → 寫上去 → 有傷害 → 褪掉（單位：幀）
	constexpr int    CROSS_WARN[2] = { 55, 40 };  // 淡紅色預告多久（第二階段比較短，比較難閃）
	constexpr int    CROSS_WRITE   = 12;          // 紅筆把叉「寫」上去要幾幀
	constexpr int    CROSS_ACTIVE  = 150;         // 寫好之後有傷害的時間
	constexpr int    CROSS_FADE    = 30;          // 最後褪掉（這段沒有傷害）
	constexpr double CROSS_SIZE    = 34;          // 叉的半寬
	constexpr double CROSS_REACH   = 30;          // 腳底離地面多近才算「踩到」（跳起來就踩不到）

	// 圈圈
	constexpr double RING_SPEED  = 3.6;
	constexpr double RING_R      = 14;
	constexpr double RING_SPREAD = 0.30;      // 第二階段三顆：左右各偏 0.3 弧度（約 17 度）
	constexpr int    RING_LIFE   = 600;
	constexpr double REFLECT_SPEED  = 7.0;    // 彈回去比丟過來快，看起來比較爽
	constexpr int    REFLECT_DAMAGE = 3;      // 一顆彈回去 = 3 發炭粉彈

	ALLEGRO_COLOR body_color(bool phase2) {
		return phase2 ? al_map_rgb(150, 20, 60) : al_map_rgb(214, 40, 40);   // 第二階段：深紅偏紫，像生氣了
	}

	// 點到線段的距離平方 → 這裡只需要「點到點」，所以寫成簡單的版本
	double dist2(double ax, double ay, double bx, double by) {
		return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
	}
}

RedPenBoss::RedPenBoss(double left, double right)
	: Enemy((left + right) / 2 - BODY_W / 2, HOVER_Y, BODY_W, BODY_H, MAX_HP, CONTACT_DAMAGE),
	  left(left), right(right), cooldown(FIRST_WAIT) {}

bool RedPenBoss::in_phase2() const {
	return hp * 2 <= MAX_HP;
}

double RedPenBoss::floor_mark() const {
	if(floor_timer < 0) return -1;
	return std::min(1.0, static_cast<double>(floor_timer) / FLOOR_MARK_FRAMES);
}

void RedPenBoss::hurt_by(int dmg, Hit src) {
	if(defeat >= 0) return;   // 已經倒下演出中：再打也沒用
	// 暈的時候被畫的東西／衝撞打到：會心一擊！傷害加倍、多暈一下（但不會超過一次暈的長度，不能無限暈）
	if(stun > 0 && src != Hit::INK) {
		dmg *= 2;
		stun = std::min(STUN_FRAMES, stun + STUN_BONUS);
		Burst::text(x + w / 2, y + h + 10, "CRITICAL x2!", 0.85f, 0.2f, 0.1f);
		Sfx::play_at(Sfx::Id::PERFECT, x + w / 2, 0.8f);
		Juice::shake(8);
		Juice::hitstop(5);
	}
	// 暈的時候：護盾不在，全額。平常：墨水彈打 SHIELD_MULT 倍，畫的東西全額
	const bool shielded = (stun == 0 && src == Hit::INK);
	if(shielded) {
		shield_flash = 10;
		++ink_blocked;
		Sfx::play_at(Sfx::Id::RING_POP, x + w / 2, 1.7f);   // 高高的「叮」：打在護盾上
	}
	// 0.75 滴血沒辦法扣：先存在 carry，滿 1 再扣。不然 1 傷害的子彈打折後（int）= 0，永遠打不動
	carry += dmg * (shielded ? SHIELD_MULT : 1.0);
	const int whole = static_cast<int>(carry);
	carry -= whole;
	if(whole > 0) take_damage(whole);
}

void RedPenBoss::start_stun() {
	stun = STUN_FRAMES;
	++stuns;
	carry = 0;
	Sfx::play_at(Sfx::Id::ENEMY_HIT, x + w / 2, 0.6f);
	Juice::shake(7);     // 打暈：重重的一下
	Juice::hitstop(5);
}

void RedPenBoss::on_bomb() {
	if(defeat >= 0) return;
	take_damage(BOMB_DAMAGE);
	rings.clear();   // 炸彈順便把飛在空中的圈圈擦掉，玩家撿到才有「救命」的感覺
}

void RedPenBoss::update() {
	++frame;
	tick_flash();
	if(defeat >= 0) { update_defeat(); return; }   // 倒下演出中：不動、不出招
	// 剛進入第二階段：吼一聲，音樂換成第二段。用 enraged 記住「吼過了」，不然之後每一幀都會再吼一次
	if(in_phase2() && !enraged) {
		enraged = true;
		Sfx::play(Sfx::Id::BOSS_PHASE2);
		Music::play(Music::Track::BOSS2);
		floor_timer = 0;   // 開始批改地板
	}
	// 批改地板：每 20 幀「唰」一聲（地上的紅叉由 Level 照著 floor_mark() 的進度畫）
	const bool marking = floor_timer >= 0 && floor_timer < FLOOR_MARK_FRAMES;
	if(marking) {
		if(floor_timer % 20 == 0) Sfx::play(Sfx::Id::BOSS_CROSS, 0.9f);
		if(++floor_timer == FLOOR_MARK_FRAMES) cooldown = std::max(cooldown, 45);   // 批改完頓一下才出招
	}
	if(shield_flash > 0) --shield_flash;
	if(stun > 0) {
		// 暈：不出招，慢慢往下沉、左右晃（離地面近一點，比較好打）；已經丟出去的叉和圈圈照常
		--stun;
		y = HOVER_Y + 60 * std::sin(std::min(1.0, (STUN_FRAMES - stun) / 30.0) * 1.5708) + std::sin(frame * 0.3) * 3;
		sync_hitbox();
		if(stun == 0) cooldown = std::max(cooldown, 45);   // 醒來先頓一下再出招，不會一醒就打
	} else {
		move();
		if(!marking) attack();   // 批改地板的時候專心改，不出招（不然太難）
	}
	update_crosses();
	update_rings();
}

void RedPenBoss::move() {
	const int ph = in_phase2();
	const double cx = x + w / 2 + dir * SPEED[ph];
	if(cx > right) dir = -1;
	if(cx < left)  dir = 1;
	x = std::max(left, std::min(cx, right)) - w / 2;
	// 上下微微浮動：不是死板的直線來回，比較像被一隻手拿著
	y = HOVER_Y + std::sin(frame * 0.05) * 8;
	sync_hitbox();
}

void RedPenBoss::attack() {
	if(--cooldown > 0) return;
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player) return;
	if(next_is_cross) {
		// 打叉：畫在主角「現在」站的地方，所以主角要在預告的這段時間內離開
		const double px = DC->player->center_x();
		crosses.push_back({ px, Terrain::surface_below(px, DC->player->bottom() - 5) });
	} else {
		throw_rings();
		Sfx::play_at(Sfx::Id::BOSS_THROW, x + w / 2);
	}
	next_is_cross = !next_is_cross;   // 兩招輪流
	cooldown = INTERVAL[in_phase2()];
}

void RedPenBoss::throw_rings() {
	DataCenter *DC = DataCenter::get_instance();
	const double sx = x + w / 2, sy = y + h;                 // 從筆尖丟出去
	const double tx = DC->player->center_x(), ty = DC->player->shape->center_y();
	const double base = std::atan2(ty - sy, tx - sx);        // 瞄準主角的角度
	// 第一階段一顆；第二階段三顆，散開成扇形，中間那顆一樣瞄準主角
	const int n = in_phase2() ? 3 : 1;
	for(int i = 0; i < n; ++i) {
		const double a = base + (i - (n - 1) / 2.0) * RING_SPREAD;
		rings.push_back({ sx, sy, std::cos(a) * RING_SPEED, std::sin(a) * RING_SPEED });
	}
}

void RedPenBoss::update_crosses() {
	DataCenter *DC = DataCenter::get_instance();
	const int warn = CROSS_WARN[in_phase2()];
	for(Cross &c : crosses) {
		++c.age;
		if(c.age == warn + 1) Sfx::play_at(Sfx::Id::BOSS_CROSS, c.x);   // 預告結束、紅筆開始寫：「唰、唰」
		// 有傷害的時段：寫完之後、開始褪掉之前
		const bool armed = c.age > warn + CROSS_WRITE && c.age <= warn + CROSS_WRITE + CROSS_ACTIVE;
		if(armed && DC->player) {
			const Player &p = *DC->player;
			const bool on_x = p.right() > c.x - CROSS_SIZE && p.left() < c.x + CROSS_SIZE;
			const bool on_ground = p.bottom() > c.ground - CROSS_REACH && p.bottom() <= c.ground + 2;
			if(on_x && on_ground) DC->player->take_damage(1);   // 主角自己有無敵時間，不會每幀扣
		}
	}
	const int total = warn + CROSS_WRITE + CROSS_ACTIVE + CROSS_FADE;
	crosses.erase(std::remove_if(crosses.begin(), crosses.end(),
		[total](const Cross &c) { return c.age >= total; }), crosses.end());
}

void RedPenBoss::update_rings() {
	DataCenter *DC = DataCenter::get_instance();
	for(Ring &r : rings) {
		if(r.reflected) { update_reflected(r); continue; }
		r.x += r.vx;
		r.y += r.vy;
		++r.age;
		// 撞到玩家畫的平台／牆：剛畫好的（0.2 秒內）→ 完美彈反，圈圈改成飛回 Boss；
		// 否則平台碎掉、圈圈也消失 —— 一樣替主角擋下了這一顆
		if(DrawnObject *d = DrawnObject::blocker(Circle(r.x, r.y, RING_R))) {
			if(d->take_hit(r.x, r.y) == DrawnObject::Block::PARRY) r.reflected = true;
			else                                                   r.alive = false;
			continue;
		}
		// 被炭粉彈打中：兩個都消失（「可以用炭粉彈打掉」）
		for(auto &b : DC->ink_bullets) {
			if(!b->is_alive()) continue;
			if(dist2(r.x, r.y, b->shape->center_x(), b->shape->center_y()) < (RING_R + 8) * (RING_R + 8)) {
				b->kill();
				r.alive = false;
				Sfx::play_at(Sfx::Id::RING_POP, r.x);
				break;
			}
		}
		if(!r.alive) continue;
		// 打到主角：用「圓心到主角矩形最近的點」的距離判斷圓和矩形有沒有碰到
		if(DC->player) {
			const Player &p = *DC->player;
			const double nx = std::max(p.left(), std::min(r.x, p.right()));
			const double ny = std::max(p.top(), std::min(r.y, p.bottom()));
			if(dist2(r.x, r.y, nx, ny) < RING_R * RING_R) {
				DC->player->take_damage(1);
				r.alive = false;
			}
		}
		if(r.x < -50 || r.x > DC->world_w + 50 || r.y > DC->world_h + 50 || r.age > RING_LIFE) r.alive = false;
	}
	rings.erase(std::remove_if(rings.begin(), rings.end(),
		[](const Ring &r) { return !r.alive; }), rings.end());
}

void RedPenBoss::update_reflected(Ring &r) {
	// 每幀重新瞄準 Boss 的中心：Boss 一直在動，直線飛會打不到。速度固定，所以一定追得上（Boss 最快 2.8）
	const double tx = shape->center_x(), ty = shape->center_y();
	const double dx = tx - r.x, dy = ty - r.y;
	const double len = std::max(1.0, std::hypot(dx, dy));
	r.vx = dx / len * REFLECT_SPEED;
	r.vy = dy / len * REFLECT_SPEED;
	r.x += r.vx;
	r.y += r.vy;
	++r.age;
	if(Circle(r.x, r.y, RING_R).overlap(*shape)) {
		take_damage(REFLECT_DAMAGE);   // 自己丟的圈圈打到自己：護盾擋不住（這本來就是 Boss 自己的紅筆）
		if(stun == 0 && is_alive()) start_stun();   // 被自己的圈圈打到：暈！（已經在暈的話不重算時間）
		r.alive = false;
	}
	if(r.age > RING_LIFE) r.alive = false;
}

void RedPenBoss::draw() {
	if(defeat >= 0) { draw_defeat(); return; }   // 倒下演出：只畫筆，不畫叉、圈圈、護盾、血條
	const int warn = CROSS_WARN[in_phase2()];
	// 1. 地上的叉（畫在筆後面）
	for(const Cross &c : crosses) {
		const float cy = static_cast<float>(c.ground - CROSS_SIZE - 4);   // 叉的下緣剛好碰到地面
		if(c.age <= warn) {
			// 預告：淡紅色、越來越清楚的細線，告訴玩家「這裡快要被打叉了」
			const float a = 0.15f + 0.35f * c.age / warn;
			const ALLEGRO_COLOR pale = al_map_rgba_f(0.9f * a, 0.3f * a, 0.3f * a, a);
			const float s = CROSS_SIZE * 0.8f;
			al_draw_line(c.x - s, cy - s, c.x + s, cy + s, pale, 3);
			al_draw_line(c.x + s, cy - s, c.x - s, cy + s, pale, 3);
		} else {
			const int t_in = c.age - warn;
			const float t = std::min(1.0f, static_cast<float>(t_in) / CROSS_WRITE);   // 寫上去的進度
			const int fade_start = CROSS_WRITE + CROSS_ACTIVE;
			if(t_in > fade_start) {
				// 褪掉：用一層紙色蓋上去，越蓋越不透明（RedPen 的顏色是固定的，所以用「蓋掉」做淡出）
				RedPen::cross(c.x, cy, CROSS_SIZE, 1);
				const float k = std::min(1.0f, static_cast<float>(t_in - fade_start) / CROSS_FADE);
				al_draw_filled_rectangle(c.x - CROSS_SIZE - 8, cy - CROSS_SIZE - 8, c.x + CROSS_SIZE + 8, cy + CROSS_SIZE + 8,
				                         al_map_rgba_f(0.99f * k, 0.99f * k, 0.976f * k, k));
			} else {
				RedPen::cross(c.x, cy, CROSS_SIZE, t);
			}
		}
	}
	// 2. 筆（暈的時候往一邊歪）＋護盾
	draw_body();
	draw_shield();
	// 3. 圈圈彈
	for(const Ring &r : rings) {
		if(r.reflected) {
			// 彈回去的圈圈：變成主角的炭粉顏色，玩家一眼看得出「這顆現在是我的」
			al_draw_circle(r.x, r.y, RING_R, al_map_rgb(45, 45, 45), 4);
			al_draw_circle(r.x, r.y, RING_R + 5, al_map_rgba_f(0.15f, 0.3f, 0.6f, 0.5f), 2);
		} else {
			RedPen::circle(r.x, r.y, RING_R, 1);
		}
	}
	// 4. 血條
	draw_hp_bar();
}

void RedPenBoss::draw_body() {
	const bool ph2 = in_phase2();
	const float cx = static_cast<float>(x + w / 2), top = static_cast<float>(y);
	const float hw = static_cast<float>(w / 2);
	const float barrel_bottom = top + 130;          // 筆身到這裡，下面是筆尖
	const float tip = top + static_cast<float>(h);
	// 受傷閃爍：整支筆變白一下
	const ALLEGRO_COLOR fill = is_flashing() ? al_map_rgb(255, 235, 235) : body_color(ph2);
	const ALLEGRO_COLOR dark = al_map_rgb(90, 15, 25);

	// 筆身與筆蓋
	al_draw_filled_rectangle(cx - hw, top, cx + hw, barrel_bottom, fill);
	al_draw_filled_rectangle(cx - hw - 3, top, cx + hw + 3, top + 36, dark);      // 筆蓋
	al_draw_filled_rectangle(cx + hw - 2, top + 6, cx + hw + 7, top + 60, dark);  // 筆夾
	// 筆尖：梯形的木頭色 + 最前面一點紅
	al_draw_filled_triangle(cx - hw, barrel_bottom, cx + hw, barrel_bottom, cx, tip, al_map_rgb(240, 220, 190));
	al_draw_filled_triangle(cx - 7, tip - 16, cx + 7, tip - 16, cx, tip, fill);
	Sketch::line(cx - hw, barrel_bottom, cx, tip);
	Sketch::line(cx + hw, barrel_bottom, cx, tip);
	Sketch::rect(cx - hw, top, w, barrel_bottom - top);

	// 老師的臉：圓眼鏡 + 眉毛（第二階段眉毛往下壓，看起來更生氣）
	const float ey = top + 70;
	al_draw_circle(cx - 10, ey, 8, al_map_rgb(30, 30, 30), 2.5f);
	al_draw_circle(cx + 10, ey, 8, al_map_rgb(30, 30, 30), 2.5f);
	al_draw_line(cx - 2, ey, cx + 2, ey, al_map_rgb(30, 30, 30), 2.5f);
	const float tilt = ph2 ? 7.0f : 3.0f;
	al_draw_line(cx - 18, ey - 14 - tilt, cx - 4, ey - 12, al_map_rgb(30, 30, 30), 3);
	al_draw_line(cx + 18, ey - 14 - tilt, cx + 4, ey - 12, al_map_rgb(30, 30, 30), 3);
	al_draw_filled_circle(cx - 10, ey + 1, 2.5f, al_map_rgb(30, 30, 30));
	al_draw_filled_circle(cx + 10, ey + 1, 2.5f, al_map_rgb(30, 30, 30));
}

void RedPenBoss::draw_shield() {
	const float cx = static_cast<float>(x + w / 2), cy = static_cast<float>(y + h / 2);
	if(stun > 0) {
		// 暈：頭上三顆轉圈的小星星（鉛筆畫的「米」字），沒有護盾
		for(int k = 0; k < 3; ++k) {
			const float a = frame * 0.12f + k * 2.094f;
			const float sx = cx + std::cos(a) * 30, sy = static_cast<float>(y) - 16 + std::sin(a) * 8;
			const ALLEGRO_COLOR ink = al_map_rgb(60, 60, 60);
			al_draw_line(sx - 6, sy, sx + 6, sy, ink, 2);
			al_draw_line(sx, sy - 6, sx, sy + 6, ink, 2);
			al_draw_line(sx - 4, sy - 4, sx + 4, sy + 4, ink, 1.5f);
			al_draw_line(sx - 4, sy + 4, sx + 4, sy - 4, ink, 1.5f);
		}
		return;
	}
	// 護盾：兩圈淡紅色的橢圓（像紅筆隨手圈起來），被墨水彈打到時亮一下
	const float a = 0.22f + 0.5f * shield_flash / 10.0f;
	const float rx = static_cast<float>(w / 2 + 26), ry = static_cast<float>(h / 2 + 18);
	const float wob = std::sin(frame * 0.07f) * 3;
	al_draw_ellipse(cx, cy, rx + wob, ry, al_map_rgba_f(0.85f * a, 0.15f * a, 0.15f * a, a), 3);
	al_draw_ellipse(cx + 2, cy - 3, rx - 4 - wob, ry + 5, al_map_rgba_f(0.85f * a * 0.6f, 0.15f * a * 0.6f, 0.15f * a * 0.6f, a * 0.6f), 2);
}

void RedPenBoss::draw_hp_bar() {
	// 血條固定在畫面最下方中央。這裡還在「世界座標」裡，所以要加上鏡頭位置，才會一直待在螢幕上同一個地方
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float bw = 420, bh = 16;
	const float bx = static_cast<float>(DC->camera_x + (DC->view_w() - bw) / 2);
	const float by = static_cast<float>(DC->camera_y + DC->view_h() - 34);
	const float k = std::max(0, hp) / static_cast<float>(MAX_HP);
	al_draw_filled_rectangle(bx, by, bx + bw, by + bh, al_map_rgb(250, 240, 240));
	al_draw_filled_rectangle(bx, by, bx + bw * k, by + bh, body_color(in_phase2()));
	Sketch::rect(bx, by, bw, bh);
	al_draw_line(bx + bw / 2, by, bx + bw / 2, by + bh, al_map_rgb(90, 15, 25), 1.5f);   // 一半的刻度：過了就是第二階段
	Text::draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(150, 20, 40), bx + bw / 2, by - 30,
	             ALLEGRO_ALIGN_CENTRE, stun > 0 ? "RED PEN TEACHER  -  STUNNED!"
	                                 : (floor_timer >= 0 && floor_timer < FLOOR_MARK_FRAMES) ? "GRADING THE FLOOR - GET OFF!"
	                                 : "RED PEN TEACHER");
	// 墨水彈一直打在護盾上、卻還沒讓牠暈過：提示玩家換個打法（暈過一次就不再提示）
	if(stuns == 0 && ink_blocked >= 10)
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(150, 20, 40), bx + bw / 2, by - 56, ALLEGRO_ALIGN_CENTRE,
		           "The red shield weakens your ink - bounce its circles back with a fresh line!");
}

// ────────────── 倒下演出（12/21 第 14 步）──────────────
namespace {
	constexpr float BREAK_Y = 95;   // 從筆的頂端往下多少斷開（臉的下面、筆身中段）
}

RedPenBoss::~RedPenBoss() {
	if(baked) al_destroy_bitmap(baked);
}

void RedPenBoss::take_damage(int dmg) {
	if(defeat >= 0) return;
	if(hp - dmg > 0) { Enemy::take_damage(dmg); return; }   // 還沒死：照一般的扣血
	start_defeat();   // 這一下會打死：先不死，開始演
}

void RedPenBoss::start_defeat() {
	hp = 0;
	defeat = 0;
	stun = 0;
	contact_damage = 0;      // 演出中碰到不會受傷
	rings.clear();
	crosses.clear();
	const double cx = x + w / 2, cy = y + h / 2;
	// 最後一擊：停 8 幀 → 1.7 秒的慢動作（30% 速度），鏡頭往筆拉近 14%，畫面大震
	Juice::hitstop(8);
	Juice::slowmo(100, 0.3);
	Juice::punch(1.14, 140, cx, cy);
	Juice::shake(12);
	Burst::splash(cx, cy, 0, -1, 26, 1.8);   // 一大把墨水往上噴
	Sfx::play_at(Sfx::Id::ENEMY_HIT, cx, 0.5f);
	Music::stop();           // 音樂淡出：接下來安靜地看它被塗掉、斷掉、蓋章
}

void RedPenBoss::update_defeat() {
	++defeat;
	if(defeat < DEFEAT_SNAP) {
		Sfx::pencil(30);     // 塗的時候：鉛筆沙沙聲（借用玩家畫線的那個聲音）
	} else if(defeat == DEFEAT_SNAP) {
		// 啪！斷成兩截
		Sfx::play(Sfx::Id::PEN_SNAP);
		Juice::shake(13);
		Juice::hitstop(5);
		Burst::rubble(x + 4, y + BREAK_Y - 8, x + w - 4, y + BREAK_Y + 8);
	}
	if(defeat >= DEFEAT_END) {
		if(baked) { al_destroy_bitmap(baked); baked = nullptr; }   // 用完就刪（不要等到程式結束才刪）
		die();   // 真的死了：OperationCenter 會播倒下聲、加 3000 分；Level 開始數「打贏了」的幀數、蓋印章
	}
}

void RedPenBoss::bake_body() {
	// 把「被塗滿的筆」畫進一張透明的圖。圖要畫成 bake_k 倍大，全螢幕放大時才不會糊
	DataCenter *DC = DataCenter::get_instance();
	const float pad = 30;
	bake_k = Render::scale() * static_cast<float>(DC->zoom);
	const int bw = static_cast<int>((w + 2 * pad) * bake_k), bh = static_cast<int>((h + 2 * pad) * bake_k);
	baked = al_create_bitmap(bw, bh);
	if(!baked) return;
	ALLEGRO_BITMAP *prev = al_get_target_bitmap();
	ALLEGRO_TRANSFORM saved, t;
	al_copy_transform(&saved, al_get_current_transform());
	al_set_target_bitmap(baked);
	al_clear_to_color(al_map_rgba(0, 0, 0, 0));
	// 世界座標的 (x - pad, y - pad) 對到圖的左上角，再放大 bake_k 倍
	al_identity_transform(&t);
	al_translate_transform(&t, static_cast<float>(-(x - pad)), static_cast<float>(-(y - pad)));
	al_scale_transform(&t, bake_k, bake_k);
	al_use_transform(&t);
	draw_body();
	Burst::draw_scribble(x - 6, y - 6, w + 12, h * 0.75, 1.0, 14, 6);
	al_set_target_bitmap(prev);
	al_use_transform(&saved);
}

void RedPenBoss::draw_defeat() {
	if(defeat < DEFEAT_SNAP) {
		// 1. 被塗掉：先畫筆，上面用鉛筆來回塗，越塗越滿（只塗筆身，筆尖留著）
		draw_body();
		Burst::draw_scribble(x - 6, y - 6, w + 12, h * 0.75, static_cast<double>(defeat) / (DEFEAT_SNAP - 4), 14, 6);
		return;
	}
	// 2. 斷成兩截：上半截往左上彈、下半截往右上彈，各自轉著掉下去
	if(!baked) bake_body();
	if(!baked) return;
	const float pad = 30, k = bake_k;
	const float bw = al_get_bitmap_width(baked), bh = al_get_bitmap_height(baked);
	const float split = (pad + BREAK_Y) * k;                        // 斷開的地方在圖裡的高度
	const float px = static_cast<float>(x + w / 2), py = static_cast<float>(y + BREAK_Y);   // 斷點（世界座標）
	const float dt = static_cast<float>(defeat - DEFEAT_SNAP);
	const ALLEGRO_COLOR white = al_map_rgba_f(1, 1, 1, 1);
	// 上半截：以「斷口中間」當旋轉中心（在圖裡是底邊中點）
	al_draw_tinted_scaled_rotated_bitmap_region(baked, 0, 0, bw, split, white, bw / 2, split,
		px - 2.2f * dt, py - 5.0f * dt + 0.32f * dt * dt, 1 / k, 1 / k, -0.045f * dt, 0);
	// 下半截：旋轉中心在圖裡是頂邊中點
	al_draw_tinted_scaled_rotated_bitmap_region(baked, 0, split, bw, bh - split, white, bw / 2, 0,
		px + 2.6f * dt, py - 2.5f * dt + 0.32f * dt * dt, 1 / k, 1 / k, 0.06f * dt, 0);
}
