#include "Furniture.h"
#include "../doodle/ShapeClassifier.h"
#include "../doodle/Doodle.h"
#include "../doodle/Sketch.h"
#include "../data/DataCenter.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr double BED_H      = 34;    // 彈簧床面離地板多高
	constexpr double BED_MIN_W  = 70, BED_MAX_W = 180;
	constexpr double SHELF_MIN_W = 40;
	constexpr double BALL_MIN_R = 10, BALL_MAX_R = 45;
	constexpr double BALL_G     = 0.5;   // 球的重力（比住戶輕一點，飄一點）
	constexpr double BALL_THROW_MAX = 20;
	constexpr double LADDER_HALF = 11;   // 梯子兩根扶手離中心多遠
	constexpr double RUNG_GAP   = 18;

	double clamp(double v, double lo, double hi) { return std::max(lo, std::min(v, hi)); }

	struct Box { double x0, y0, x1, y1; };
	Box box_of(const std::vector<Point> &s) {
		Box b{ 1e9, 1e9, -1e9, -1e9 };
		for(const Point &p : s) {
			b.x0 = std::min(b.x0, p.x); b.x1 = std::max(b.x1, p.x);
			b.y0 = std::min(b.y0, p.y); b.y1 = std::max(b.y1, p.y);
		}
		return b;
	}
	float pan_of(double x) {
		const double half = DataCenter::get_instance()->window_width / 2.0;
		return static_cast<float>(clamp((x - half) / half, -1, 1) * 0.4);
	}
}

const char *Furniture::kind_name(Kind k) {
	switch(k) {
		case Kind::SHELF:  return "SHELF";
		case Kind::BED:    return "BED";
		case Kind::BALL:   return "BALL";
		case Kind::LADDER: return "LADDER";
		case Kind::ART:    return "ART";
	}
	return "ART";
}

Furniture Furniture::from_stroke(const std::vector<Point> &stroke, const Pet::Room &room) {
	// 跟關卡同一套辨識，只是「辨識結果 → 變成什麼」不一樣
	Kind k = Kind::ART;
	switch(ShapeClassifier::classify_stroke(stroke)) {
		case StrokeShape::PLATFORM: k = Kind::SHELF;  break;
		case StrokeShape::SPRING:   k = Kind::BED;    break;
		case StrokeShape::BALL:     k = Kind::BALL;   break;
		case StrokeShape::WALL:     k = Kind::LADDER; break;   // 家裡的牆會把住戶關住：直線改成梯子
		case StrokeShape::NONE:     k = Kind::ART;    break;   // 認不出來：留在牆上當壁畫
	}
	return Furniture(k, stroke, room);
}

Furniture::Furniture(Kind k, const std::vector<Point> &s, const Pet::Room &room) : kind(k), stroke(s) {
	shape_from_stroke(room);
}

void Furniture::shape_from_stroke(const Pet::Room &room) {
	const Box b = box_of(stroke);
	const double cx = (b.x0 + b.x1) / 2;
	switch(kind) {
		case Kind::SHELF: {
			// 手畫的線不會完全水平：取平均高度，拉成一條直的板子（才站得穩）
			double sum = 0;
			for(const Point &p : stroke) sum += p.y;
			y = clamp(sum / stroke.size(), room.top + 30, room.floor - 30);   // 太低的架子沒意義、太高會撞天花板
			x0 = clamp(b.x0, room.left + 4, room.right - 4);
			x1 = clamp(b.x1, room.left + 4, room.right - 4);
			if(x1 - x0 < SHELF_MIN_W) { x0 = clamp(cx - SHELF_MIN_W / 2, room.left + 4, room.right - 4 - SHELF_MIN_W); x1 = x0 + SHELF_MIN_W; }
			break;
		}
		case Kind::BED: {
			// 床一定放在地板上：寬度照畫的寬度（有上下限），位置照畫的中間
			const double w = clamp(b.x1 - b.x0, BED_MIN_W, BED_MAX_W);
			x0 = clamp(cx - w / 2, room.left + 4, room.right - 4 - w);
			x1 = x0 + w;
			y = room.floor - BED_H;
			bottom = room.floor;
			break;
		}
		case Kind::BALL:
			ox = cx;
			oy = (b.y0 + b.y1) / 2;
			r = clamp(((b.x1 - b.x0) + (b.y1 - b.y0)) / 4, BALL_MIN_R, BALL_MAX_R);
			bx = clamp(ox, room.left + r, room.right - r);
			by = std::min(oy, room.floor - r);
			vx = vy = spin = 0;
			break;
		case Kind::LADDER: {
			double sum = 0;
			for(const Point &p : stroke) sum += p.x;
			x0 = x1 = clamp(sum / stroke.size(), room.left + LADDER_HALF + 4, room.right - LADDER_HALF - 4);
			y = clamp(b.y0, room.top + 20, room.floor - 40);   // 頂端；底端一定在地板（梯子靠著地）
			bottom = room.floor;
			break;
		}
		case Kind::ART:
			for(Point &p : stroke) p.y = std::min(p.y, room.floor);   // 壁畫不要畫進地板
			break;
	}
}

void Furniture::fit(const Pet::Room &room) {
	// 這件家具最右邊在哪：超出房間就整件往左挪（只會在「全螢幕存檔、視窗模式打開」時發生）
	double right = 0, left = 1e9;
	switch(kind) {
		case Kind::SHELF: case Kind::BED: left = x0; right = x1; break;
		case Kind::BALL:   left = bx - r; right = bx + r; break;
		case Kind::LADDER: left = x0 - LADDER_HALF; right = x0 + LADDER_HALF; break;
		case Kind::ART: { const Box b = box_of(stroke); left = b.x0; right = b.x1; break; }
	}
	double dx = 0;
	if(right > room.right - 4) dx = (room.right - 4) - right;
	if(left + dx < room.left + 4) dx = (room.left + 4) - left;   // 房間比家具還窄：至少左邊對齊
	if(dx == 0) return;
	for(Point &p : stroke) p.x += dx;
	x0 += dx; x1 += dx; bx += dx; ox += dx;
}

// ───────────────────────── 球的物理 ─────────────────────────

double Furniture::speed() const { return std::hypot(vx, vy); }

void Furniture::update(const Pet::Room &room) {
	if(squash > 0) --squash;
	if(kind != Kind::BALL) return;
	if(kick_cd > 0) --kick_cd;
	if(held) return;
	const double prev_bottom = by + r;
	vy += BALL_G;
	bx += vx;
	by += vy;
	spin += vx / r;   // 滾動：往前走了 vx，轉了 vx / r 弧度（圓周長 = 2πr）
	// 牆、天花板
	if(bx - r < room.left)  { bx = room.left + r;  vx = -vx * 0.7; }
	if(bx + r > room.right) { bx = room.right - r; vx = -vx * 0.7; }
	if(by - r < 10)         { by = 10 + r;         vy = std::fabs(vy) * 0.5; }
	// 落在面上：跟住戶一樣，只有「從上面掉下來」才算（單向平台）
	if(vy > 0) {
		const double bottom_now = by + r;
		const Pet::Surface *best = nullptr;
		for(const Pet::Surface &s : room.surfaces)
			if(prev_bottom <= s.y + 0.01 && bottom_now >= s.y && bx >= s.x0 && bx <= s.x1 && s.y < room.floor
			   && (!best || s.y < best->y))
				best = &s;
		double land_y = -1;
		bool bouncy = false;
		if(best) { land_y = best->y; bouncy = best->bouncy; }
		else if(bottom_now >= room.floor) land_y = room.floor;
		if(land_y >= 0) {
			by = land_y - r;
			if(vy > 3) Sfx::play(Sfx::Id::BALL_KICK, 0.75f, pan_of(bx));   // 落地「咚」（太小的彈跳不出聲，不然一直響）
			// 彈簧床比較有彈性（保留 90% 的速度），一般的面只保留 55%；兩種都會越彈越低，最後停下來。
			// （一開始寫成「床至少彈 7」，球掉到床上就會永遠彈下去，還每下都「咚」一聲）
			if(vy > 1.2) vy = -vy * (bouncy ? 0.9 : 0.55);
			else         vy = 0;                              // 彈不太起來了：停在面上
		}
	}
	// 停在面上的時候：地面摩擦，慢慢停下來
	if(vy == 0) {
		vx *= 0.985;
		if(std::fabs(vx) < 0.03) vx = 0;
	}
}

void Furniture::kick(double kvx, double kvy) {
	vx = kvx;
	vy = kvy;
	kick_cd = 20;
	Sfx::play(Sfx::Id::BALL_KICK, 1.0f, pan_of(bx));
}

void Furniture::grab(double mx, double my) {
	held = true;
	grab_dx = mx - bx;
	grab_dy = my - by;
	vx = vy = 0;
}

void Furniture::drag_to(double mx, double my) {
	if(!held) return;
	spin += (mx - grab_dx - bx) / r;
	bx = mx - grab_dx;
	by = my - grab_dy;
}

void Furniture::release(double rvx, double rvy) {
	held = false;
	vx = clamp(rvx, -BALL_THROW_MAX, BALL_THROW_MAX);
	vy = clamp(rvy, -BALL_THROW_MAX, BALL_THROW_MAX);
}

// ───────────────────────── 點到了沒、畫 ─────────────────────────

bool Furniture::contains(double mx, double my) const {
	switch(kind) {
		case Kind::SHELF:  return mx >= x0 - 4 && mx <= x1 + 4 && my >= y - 10 && my <= y + 24;
		case Kind::BED:    return mx >= x0 && mx <= x1 && my >= y - 6 && my <= bottom;
		case Kind::BALL:   return std::hypot(mx - bx, my - by) <= r + 6;
		case Kind::LADDER: return std::fabs(mx - x0) <= LADDER_HALF + 6 && my >= y - 6 && my <= bottom;
		case Kind::ART:
			for(const Point &p : stroke)
				if(std::hypot(mx - p.x, my - p.y) <= 9) return true;
			return false;
	}
	return false;
}

void Furniture::draw(int frame) const {
	(void)frame;
	const int seed = Sketch::seed();
	switch(kind) {
		case Kind::SHELF: {
			// 木板 + 兩個三角形托架（釘在牆上）
			al_draw_filled_rectangle(x0, y, x1, y + 9, al_map_rgb(222, 196, 150));
			Sketch::rect(x0, y, x1 - x0, 9);
			if(x1 - x0 >= 50) {
				for(int side = 0; side < 2; ++side) {
					const float bxk = side == 0 ? x0 + 12 : x1 - 12;
					const float dir = side == 0 ? 1 : -1;
					Sketch::line(bxk, y + 9, bxk, y + 24);
					Sketch::line(bxk, y + 24, bxk + dir * 14, y + 9);
				}
			}
			break;
		}
		case Kind::BED: {
			// 有人在上面彈的時候，床墊往下壓一點
			const float sq = squash * 0.8f;
			const float top = y + sq, mat_h = 13;
			// 底下的彈簧：3～5 根小鋸齒
			const int n = std::max(3, std::min(5, static_cast<int>((x1 - x0) / 36)));
			Strokes springs;
			for(int k = 0; k < n; ++k) {
				const float sx = x0 + (x1 - x0) * (k + 0.5f) / n;
				std::vector<Point> z;
				const float z0 = top + mat_h, z1 = bottom - 4;
				for(int j = 0; j <= 6; ++j) z.push_back(Point(sx + ((j % 2) ? 6 : -6), z0 + (z1 - z0) * j / 6));
				springs.push_back(z);
			}
			Doodle::draw_strokes(springs, 0, 0, seed);
			Sketch::line(x0 + 4, bottom - 2, x1 - 4, bottom - 2);   // 底座
			al_draw_filled_rounded_rectangle(x0, top, x1, top + mat_h, 6, 6, al_map_rgb(196, 220, 245));
			Sketch::rect(x0, top, x1 - x0, mat_h);
			break;
		}
		case Kind::BALL: {
			// 淡淡的底色 + 玩家畫的那一筆（縮放到半徑 r、跟著 spin 轉）
			al_draw_filled_circle(bx, by, r * 0.92, al_map_rgb(250, 222, 150));
			const Box b = box_of(stroke);
			const double drawn_r = std::max(1.0, ((b.x1 - b.x0) + (b.y1 - b.y0)) / 4);
			const double k = r / drawn_r, c = std::cos(spin), s = std::sin(spin);
			std::vector<Point> pts;
			for(const Point &p : stroke) {
				const double dx = (p.x - ox) * k, dy = (p.y - oy) * k;
				pts.push_back(Point(bx + dx * c - dy * s, by + dx * s + dy * c));
			}
			Doodle::draw_strokes({ pts }, 0, 0, seed);
			break;
		}
		case Kind::LADDER: {
			Sketch::line(x0 - LADDER_HALF, y, x0 - LADDER_HALF, bottom);
			Sketch::line(x0 + LADDER_HALF, y, x0 + LADDER_HALF, bottom);
			for(double ry = bottom - 12; ry > y + 4; ry -= RUNG_GAP)
				Sketch::line(x0 - LADDER_HALF, ry, x0 + LADDER_HALF, ry);
			break;
		}
		case Kind::ART:
			Doodle::draw_strokes({ stroke }, 0, 0, seed);
			break;
	}
}

// ───────────────────────── 存檔 ─────────────────────────

std::string Furniture::to_line() const {
	std::string s = std::string("F ") + kind_name(kind) + " " + std::to_string(static_cast<int>(stroke.size()));
	char buf[48];
	for(const Point &p : stroke) {
		std::snprintf(buf, sizeof(buf), " %.1f %.1f", p.x, p.y);
		s += buf;
	}
	return s;
}

bool Furniture::from_line(const std::string &line, const Pet::Room &room, std::vector<Furniture> &into) {
	std::istringstream in(line);
	std::string tag, name;
	int n = 0;
	if(!(in >> tag >> name >> n) || tag != "F" || n < 1 || n > 5000) return false;
	Kind k;
	if(name == "SHELF") k = Kind::SHELF;
	else if(name == "BED") k = Kind::BED;
	else if(name == "BALL") k = Kind::BALL;
	else if(name == "LADDER") k = Kind::LADDER;
	else if(name == "ART") k = Kind::ART;
	else return false;
	std::vector<Point> pts;
	for(int i = 0; i < n; ++i) {
		double px, py;
		if(!(in >> px >> py)) return false;   // 點數不夠：這一行壞掉了，整行不要
		pts.push_back(Point(px, py));
	}
	into.emplace_back(k, pts, room);
	return true;
}
