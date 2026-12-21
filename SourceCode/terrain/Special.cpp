#include "Special.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../player/Player.h"
#include "../doodle/Sketch.h"
#include "../effect/Burst.h"
#include "../effect/RedPen.h"
#include "../effect/Juice.h"
#include "../render/Render.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr int TOO_WEAK_COOLDOWN = 150;   // 草稿牆「TOO WEAK!」提示：2.5 秒最多一次
	int too_weak_cooldown = 0;               // 全部草稿牆共用：一排牆一起被打時只跳一次字

	ALLEGRO_COLOR ink(float a = 1) { return al_map_rgba_f(0.16f * a, 0.16f * a, 0.16f * a, a); }   // 預乘 alpha
}

// ────────────── X 禁畫區 ──────────────
void NoDrawZone::draw() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float l = left, t = top, r = right, b = bottom;
	// 1. 立可白帶：淡淡的藍灰色（考卷是白的，純白會看不見）
	al_draw_filled_rectangle(l, t, r, b, al_map_rgb(226, 233, 242));
	// 2. 反光：幾條白色的粗斜線，慢慢往右滑（看起來亮亮的、塗了一層東西）
	const float shift = static_cast<float>(DC->tick % 120) / 120.0f * 60.0f;
	for(float x = l - (b - t) + shift; x < r; x += 60) {
		const float x0 = std::max(x, l), x1 = std::min(x + (b - t), r);
		if(x0 < x1) al_draw_line(x0, b - (x0 - x), x1, b - (x1 - x), al_map_rgb(250, 252, 255), 7);
	}
	// 3. 虛線外框：筆伸進來時變紅
	const ALLEGRO_COLOR edge = flash > 0 ? al_map_rgb(220, 60, 60) : al_map_rgb(130, 150, 180);
	const float w = flash > 0 ? 3.0f : 2.0f;
	for(float x = l; x < r; x += 14) {
		al_draw_line(x, t, std::min(x + 8, r), t, edge, w);
		al_draw_line(x, b, std::min(x + 8, r), b, edge, w);
	}
	for(float y = t; y < b; y += 14) {
		al_draw_line(l, y, l, std::min(y + 8, b), edge, w);
		al_draw_line(r, y, r, std::min(y + 8, b), edge, w);
	}
	// 4. 中間一個「鉛筆打叉」的小圖示 + NO DRAWING
	const float cx = (l + r) / 2, cy = t + std::min(40.0f, (b - t) / 2);
	al_draw_line(cx - 14, cy + 8, cx + 10, cy - 12, ink(0.6f), 4);                    // 鉛筆
	al_draw_line(cx - 16, cy - 12, cx + 12, cy + 12, al_map_rgb(220, 60, 60), 3);     // 紅色斜線劃掉
	Text::draw(FC->courier_new[FontSize::SMALL], flash > 0 ? al_map_rgb(200, 50, 50) : al_map_rgb(120, 135, 160),
		cx, cy + 16, ALLEGRO_ALIGN_CENTRE, "NO DRAWING");
}

// ────────────── D 草稿牆 ──────────────
bool DraftWall::on_impact(Impact what) {
	const double cx = (left + right) / 2;
	switch(what) {
		case Impact::SHOT:
			// 一般墨水彈：彈開。偶爾跳一次「TOO WEAK!」，告訴玩家要換打法
			shake = 4;
			if(tink_cooldown == 0) { Sfx::play_at(Sfx::Id::WALL_TINK, cx); tink_cooldown = 8; }
			if(too_weak_cooldown == 0) {
				Burst::text(cx, top - 10, "TOO WEAK!", 0.45f, 0.45f, 0.45f);
				too_weak_cooldown = TOO_WEAK_COOLDOWN;
			}
			return false;
		case Impact::HEAVY_SHOT:
			// COMPLEX 的重擊：裂一道
			shake = 8;
			if(--hp <= 0) { smash(); return true; }
			Sfx::play_at(Sfx::Id::WALL_CRACK, cx);
			return false;
		case Impact::BOWLING:
		case Impact::DASH:
			smash();   // 保齡球、BALL 衝撞：一下就碎
			return true;
		default:
			return false;   // 小球撞到會彈開、被彈飛的敵人撞到沒事
	}
}

void DraftWall::smash() {
	hp = 0;
	remove();
	Sfx::play_at(Sfx::Id::WALL_BREAK, (left + right) / 2);
	Burst::rubble(left, top, right, bottom);
	Juice::shake(7);
	Juice::hitstop(3);
}

void DraftWall::tick() {
	if(tink_cooldown > 0) --tink_cooldown;
	if(shake > 0) --shake;
	if(too_weak_cooldown > 0) --too_weak_cooldown;   // 共用的冷卻：每一面牆都會減，所以一幀可能減好幾次，沒關係（只是提早一點）
}

void DraftWall::draw() {
	const float ox = shake > 0 ? static_cast<float>(((shake % 2) ? 2 : -2)) : 0.0f;   // 被打到：左右抖
	const float l = left + ox, t = top, r = right + ox, b = bottom;
	// 1. 底色：鉛筆塗得很黑的一團
	al_draw_filled_rectangle(l, t, r, b, al_map_rgb(150, 148, 142));
	// 2. 交叉斜線：兩個方向都畫，比一般方塊黑很多 —— 一看就知道「這個比較厚、比較硬」
	for(float c = l - (b - t); c < r; c += 9) {
		const float a0 = std::max(c, l), a1 = std::min(c + (b - t), r);
		if(a0 < a1) {
			al_draw_line(a0, b - (a0 - c), a1, b - (a1 - c), al_map_rgb(70, 70, 68), 1.6f);   // ／
			al_draw_line(a0, t + (a0 - c), a1, t + (a1 - c), al_map_rgb(85, 85, 82), 1.4f);   // ＼
		}
	}
	// 3. 亂亂的草稿圈圈（像寫錯一直塗掉）
	const float cx = (l + r) / 2;
	for(float y = t + 22; y < b - 10; y += 40)
		for(int k = 0; k < 3; ++k)
			al_draw_ellipse(cx + Sketch::noise(static_cast<unsigned>(y) + k, 7) * 6, y + k * 3, 15 - k * 3, 8 + k, al_map_rgb(40, 40, 40), 2);
	Sketch::rect(l, t, r - l, b - t);
	// 4. 裂痕：被重擊打過幾下就有幾道白色的鋸齒
	for(int c = 0; c < HP - hp; ++c) {
		const float x0 = l + (r - l) * (0.3f + 0.4f * c);
		float px = x0, py = t;
		for(float y = t + 14; y <= b; y += 14) {
			const float nx = x0 + ((static_cast<int>(y / 14) % 2) ? 7.0f : -7.0f);
			al_draw_line(px, py, nx, y, al_map_rgb(250, 248, 240), 3);
			px = nx; py = y;
		}
	}
}

// ────────────── L 考卷夾縫 ──────────────
void PaperSlit::on_player(Player &p) {
	const bool overlap = p.right() > left && p.left() < right && p.bottom() > top && p.top() < bottom;
	if(p.get_type() == DoodleType::LONG) {
		// 扁扁的 LONG：側面、底下都不擋，可以從紙縫滑過去；只保留「從上面掉下來可以站在上面」
		if(overlap && p.get_vy() >= 0 && p.prev_bottom() <= top + 0.5) p.land_on(top);
		else if(overlap) glow = 10;
		return;
	}
	// 其他體型：跟牆一樣。撞到側面的話跳一句「LONG ONLY!」，告訴玩家要換誰才過得去
	const bool from_side = overlap && !(p.get_vy() >= 0 && p.prev_bottom() <= top + 0.5);
	Block::on_player(p);
	if(from_side && hint_cooldown == 0) {
		Burst::text((left + right) / 2, top - 12, "LONG ONLY!", 0.25f, 0.4f, 0.75f);
		Sfx::play(Sfx::Id::UI_DENY);
		hint_cooldown = 150;
	}
}

void PaperSlit::draw() {
	const float l = left, t = top, r = right, b = bottom;
	// 一疊考卷：白紙底 + 一條一條紙的邊（左右兩端長短不齊，看起來是一張一張疊起來的）
	al_draw_filled_rectangle(l, t, r, b, glow > 0 ? al_map_rgb(232, 240, 252) : al_map_rgb(246, 244, 236));
	int i = 0;
	for(float y = t + 5; y < b; y += 7, ++i) {
		const float jl = Sketch::noise(static_cast<unsigned>(y * 3), 11) * 4;
		const float jr = Sketch::noise(static_cast<unsigned>(y * 3), 12) * 4;
		al_draw_line(l + 2 + jl, y, r - 2 + jr, y, al_map_rgb(165, 165, 160), (i % 4 == 0) ? 1.8f : 1.0f);
	}
	Sketch::line(l, t, r, t);   // 上緣：可以站
	// 中間一個淡藍色的雙箭頭「<->」：這裡穿得過去（只是 LONG 才行）
	const float cx = (l + r) / 2, cy = (t + b) / 2;
	const ALLEGRO_COLOR blue = glow > 0 ? al_map_rgb(70, 120, 210) : al_map_rgb(110, 145, 205);
	al_draw_filled_rectangle(cx - 18, cy - 8, cx + 18, cy + 8, al_map_rgb(246, 244, 236));   // 先把紙線蓋掉，箭頭才清楚
	al_draw_line(cx - 14, cy, cx + 14, cy, blue, 2.5f);
	al_draw_line(cx - 14, cy, cx - 8, cy - 5, blue, 2.5f);
	al_draw_line(cx - 14, cy, cx - 8, cy + 5, blue, 2.5f);
	al_draw_line(cx + 14, cy, cx + 8, cy - 5, blue, 2.5f);
	al_draw_line(cx + 14, cy, cx + 8, cy + 5, blue, 2.5f);
	// 頂上掛一個小標籤「LONG」：寫在紙疊外面，才不會跟紙的線疊在一起看不清楚
	FontCenter *FC = FontCenter::get_instance();
	Text::draw(FC->courier_new[FontSize::SMALL], blue, cx, t - 24, ALLEGRO_ALIGN_CENTRE, "LONG");
}

// ────────────── Y 閘門 ──────────────
void Gate::on_signal(int g) {
	if(g != group || opening > 0) return;
	opening = 1;
	Sfx::play_at(Sfx::Id::GATE_OPEN, (left + right) / 2);
	Juice::shake(3);
}

void Gate::tick() {
	if(opening == 0) return;
	if(++opening >= OPEN_FRAMES) remove();   // 捲完了：從場上拿掉
}

void Gate::draw() {
	// 打開的動畫：從下往上捲起來，剩下的高度越來越少，底下有一捲紙
	const float k = std::min(1.0f, static_cast<float>(opening) / OPEN_FRAMES);
	const float l = left, t = top, r = right;
	const float b = bottom - (bottom - top) * k;
	if(b - t > 1) {
		// 牛皮紙色的紙板 + 直條紋
		al_draw_filled_rectangle(l, t, r, b, al_map_rgb(222, 200, 160));
		for(float x = l + 8; x < r - 4; x += 10) al_draw_line(x, t, x, b, al_map_rgb(190, 165, 120), 1.5f);
		Sketch::rect(l, t, r - l, b - t);
		// 上下各一條膠帶（斜斜的、半透明）
		const ALLEGRO_COLOR tape = al_map_rgba_f(0.55f, 0.55f, 0.48f, 0.6f);
		al_draw_line(l - 4, t + 10, r + 4, t + 18, tape, 10);
		if(b - t > 60) al_draw_line(l - 4, b - 16, r + 4, b - 10, tape, 10);
		// 中間一個鎖頭（關著的時候才畫）
		if(opening == 0) {
			const float cx = (l + r) / 2, cy = (t + b) / 2;
			al_draw_arc(cx, cy - 6, 8, 3.1416f, 3.1416f, al_map_rgb(60, 60, 60), 3);
			al_draw_filled_rectangle(cx - 11, cy - 6, cx + 11, cy + 10, al_map_rgb(90, 90, 90));
			al_draw_filled_circle(cx, cy + 1, 2.5f, al_map_rgb(230, 230, 230));
		}
	}
	if(opening > 0) {
		// 捲起來的那一捲：一個扁扁的圓柱
		al_draw_filled_rounded_rectangle(l - 3, b - 7, r + 3, b + 7, 7, 7, al_map_rgb(205, 180, 135));
		al_draw_rounded_rectangle(l - 3, b - 7, r + 3, b + 7, 7, 7, al_map_rgb(60, 60, 60), 2);
	}
}

// ────────────── T 開關 ──────────────
bool Switch::on_impact(Impact what) {
	if(pressed > 0) return false;
	// 只認「有份量的東西撞上來」：子彈打不開（不然隔著半個畫面射一槍就解完了）
	if(what != Impact::BALL && what != Impact::BOWLING && what != Impact::DASH && what != Impact::THROWN_ENEMY)
		return false;
	pressed = 1;
	Sfx::play_at(Sfx::Id::SWITCH_HIT, (left + right) / 2);
	Burst::text((left + right) / 2, top - 6, "CHECK!", 0.85f, 0.15f, 0.15f);
	Terrain::signal(group);
	return false;   // 開關不擋東西：撞它的球照樣繼續滾
}

void Switch::draw() {
	DataCenter *DC = DataCenter::get_instance();
	const float cx = (left + right) / 2, cy = (top + bottom) / 2;
	// 1. 連到閘門的虛線：沒按之前淡淡的灰；按下去變紅，1 秒後慢慢淡掉
	float a = 0.35f;
	ALLEGRO_COLOR c = al_map_rgba_f(0.45f * a, 0.45f * a, 0.45f * a, a);
	if(pressed > 0) {
		a = pressed < 60 ? 1.0f : std::max(0.0f, 1.0f - (pressed - 60) / 30.0f);
		c = al_map_rgba_f(0.85f * a, 0.2f * a, 0.2f * a, a);
	}
	if(a > 0) {
		const double dx = gate_x - cx, dy = gate_y - cy, len = std::hypot(dx, dy);
		for(double s = 30; s < len - 10; s += 16)
			al_draw_line(cx + dx / len * s, cy + dy / len * s, cx + dx / len * std::min(s + 8, len), cy + dy / len * std::min(s + 8, len), c, 2);
	}
	// 2. 靶心：一個空格「( )」，沒按之前會一縮一放，吸引玩家注意
	const float pulse = pressed > 0 ? 0 : std::sin(DC->tick * 0.12f) * 2;
	al_draw_filled_circle(cx, cy, 18 + pulse, al_map_rgb(255, 255, 255));
	Sketch::circle(cx, cy, 18 + pulse);
	Sketch::circle(cx, cy, 7);
	al_draw_arc(cx, cy, 24 + pulse, 2.4f, 1.4f, ink(0.8f), 2);    // 左括號 (
	al_draw_arc(cx, cy, 24 + pulse, -0.7f, 1.4f, ink(0.8f), 2);   // 右括號 )
	// 3. 按下去：紅筆打一個勾（兩筆，跟考卷批改同一支筆）
	if(pressed > 0) {
		const float t = std::min(1.0f, pressed / 14.0f);
		RedPen::stroke(cx - 14, cy - 2, cx - 4, cy + 12, std::min(1.0f, t * 2), 5);
		if(t > 0.5f) RedPen::stroke(cx - 4, cy + 12, cx + 20, cy - 18, (t - 0.5f) * 2, 5);
	}
}
