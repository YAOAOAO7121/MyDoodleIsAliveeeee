#include "Burst.h"
#include "../render/Render.h"
#include "../data/FontCenter.h"
#include "../doodle/Sketch.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr int    PIECE_LIFE   = 40;    // 碎片飛多久
	constexpr int    PIECE_STEP   = 3;     // 每 3 個點切一段
	constexpr double GRAVITY      = 0.4;
	constexpr int    PERFECT_LIFE = 45;
	constexpr int    RING_FRAMES  = 15;    // 擴散圈只有前 15 幀

	// 碎片：一小段鉛筆線，記「中心」和「兩端相對中心的位置」，這樣才能繞中心旋轉
	struct Piece {
		double x, y, vx, vy;
		double ax, ay, bx, by;   // 兩端（相對中心）
		double angle = 0, spin;
		int life = PIECE_LIFE;
	};
	struct Pop { double x, y; int life = PERFECT_LIFE; };
	// 飄字：存一份 std::string（不存 const char*：呼叫的人傳進來的字串可能是暫時的）
	struct Word { double x, y; std::string msg; float r, g, b; int life = PERFECT_LIFE; };

	// 墨水滴（12/21）：子彈打中的時候噴出來，有重力，會在空中拉出一小段殘影
	struct Drop { double x, y, vx, vy, r; int life; };
	constexpr int DROP_LIFE = 24;
	// 打中的那一下：一個白色的放射狀小星星（外面描黑邊，在深色的敵人身上也看得到），只亮 7 幀
	struct Spark { double x, y; int life; };
	constexpr int SPARK_LIFE = 7;

	std::vector<Piece> pieces;
	std::vector<Pop> pops;
	std::vector<Word> words;
	std::vector<Drop> drops;
	std::vector<Spark> sparks;
	unsigned drop_seed = 7;
	double drop_rand() {   // 0～1 的小亂數（特效用，不影響遊戲規則）
		drop_seed = drop_seed * 1103515245u + 12345u;
		return ((drop_seed >> 8) & 0xFFFF) / 65535.0;
	}
	unsigned salt = 0;           // 每次碎掉的噴法都不一樣
}

void Burst::shatter(const std::vector<Point> &stroke) {
	if(stroke.size() < 2) return;
	// 先找整筆的中心：碎片從中心往外噴
	double cx = 0, cy = 0;
	for(const Point &p : stroke) { cx += p.x; cy += p.y; }
	cx /= stroke.size(); cy /= stroke.size();
	++salt;
	for(size_t i = 0; i + 1 < stroke.size(); i += PIECE_STEP) {
		const Point &a = stroke[i];
		const Point &b = stroke[std::min(i + PIECE_STEP, stroke.size() - 1)];
		Piece pc;
		pc.x = (a.x + b.x) / 2;  pc.y = (a.y + b.y) / 2;
		pc.ax = a.x - pc.x;      pc.ay = a.y - pc.y;
		pc.bx = b.x - pc.x;      pc.by = b.y - pc.y;
		// 往「離中心」的方向噴，再加一點亂數；一定帶一點往上的速度，看起來像被打飛
		const double dx = pc.x - cx, dy = pc.y - cy;
		const double len = std::max(1.0, std::hypot(dx, dy));
		const unsigned key = salt * 131 + static_cast<unsigned>(i);
		pc.vx = dx / len * 2.5 + Sketch::noise(key, 1) * 1.5;
		pc.vy = dy / len * 1.5 - 2.5 - std::fabs(Sketch::noise(key, 2)) * 2;
		pc.spin = Sketch::noise(key, 3) * 0.25;
		pieces.push_back(pc);
	}
}

void Burst::perfect(double x, double y) {
	pops.push_back({ x, y });
}

void Burst::splash(double x, double y, double dir_x, double dir_y, int n, double power) {
	// 主要往「子彈飛的方向」噴（打穿過去的感覺），再加上往四面八方的散射，越小的滴飛越快
	const double len = std::hypot(dir_x, dir_y);
	const double ux = len > 0 ? dir_x / len : 0, uy = len > 0 ? dir_y / len : 0;
	for(int i = 0; i < n; ++i) {
		const double a = drop_rand() * 6.2832, spread = 1.2 + drop_rand() * 2.6;   // 往四周散開一點，不要擠成一坨
		const double r = 2.2 + drop_rand() * 3.0;
		const double speed = power * (2.5 + drop_rand() * 4.0) * (4.5 / (r + 1.5));
		drops.push_back({ x, y, ux * speed + std::cos(a) * spread * power, uy * speed + std::sin(a) * spread * power - 1.0, r,
		                  DROP_LIFE - static_cast<int>(drop_rand() * 8) });
	}
}

void Burst::spark(double x, double y) {
	sparks.push_back({ x, y, SPARK_LIFE });
}

void Burst::draw_scribble(double l, double t, double w, double h, double progress, int strokes, float thickness) {
	const double done = strokes * std::max(0.0, std::min(1.0, progress));
	for(int i = 0; i < strokes && i < done; ++i) {
		// 第 i 筆：斜斜地從一邊劃到另一邊，下一筆反過來 → 連起來是鋸齒，跟人塗掉字的手勢一樣
		const double y0 = t + h * i / strokes, y1 = t + h * (i + 1.4) / strokes;
		const double k = std::min(1.0, done - i);   // 最後一筆只畫到一半
		const double xa = (i % 2) ? l + w : l, xb = (i % 2) ? l : l + w;
		al_draw_line(xa, y0, xa + (xb - xa) * k, y0 + (y1 - y0) * k, al_map_rgb(55, 55, 55), thickness);
	}
}

void Burst::text(double x, double y, const std::string &msg, float r, float g, float b) {
	words.push_back({ x, y, msg, r, g, b });
}

void Burst::rubble(double l, double t, double r, double b) {
	// 不另外寫一套碎片：把「外框 + 幾條斜線」排成一串點，交給 shatter() —— 它本來就會把一串點切成碎片噴出去
	std::vector<Point> pts;
	const double step = 12;
	for(double x = l; x < r; x += step) pts.push_back(Point(x, t));
	for(double y = t; y < b; y += step) pts.push_back(Point(r, y));
	for(double x = r; x > l; x -= step) pts.push_back(Point(x, b));
	for(double y = b; y > t; y -= step) pts.push_back(Point(l, y));
	shatter(pts);
	// 裡面的斜線：一條一條各自碎（每條只有兩個點 → 一塊碎片）
	for(double c = l; c < r; c += 20) {
		const double y0 = t + std::fmod(c - l, 40.0);
		if(y0 + 16 < b) shatter({ Point(c, y0), Point(c + 10, y0 + 16), Point(c + 14, y0 + 22) });
	}
}

void Burst::update() {
	for(Piece &p : pieces) {
		p.vy += GRAVITY;
		p.x += p.vx;
		p.y += p.vy;
		p.angle += p.spin;
		--p.life;
	}
	for(Pop &p : pops) --p.life;
	for(Word &w : words) --w.life;
	for(Drop &d : drops) {
		d.vy += GRAVITY * 0.8;
		d.vx *= 0.96;
		d.x += d.vx;
		d.y += d.vy;
		--d.life;
	}
	drops.erase(std::remove_if(drops.begin(), drops.end(), [](const Drop &d) { return d.life <= 0; }), drops.end());
	for(Spark &s : sparks) --s.life;
	sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const Spark &s) { return s.life <= 0; }), sparks.end());
	pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const Piece &p) { return p.life <= 0; }), pieces.end());
	pops.erase(std::remove_if(pops.begin(), pops.end(), [](const Pop &p) { return p.life <= 0; }), pops.end());
	words.erase(std::remove_if(words.begin(), words.end(), [](const Word &w) { return w.life <= 0; }), words.end());
}

void Burst::draw() {
	// 墨水滴：一顆實心的點 + 往回拉一小段殘影（速度越快拉越長），最後 10 幀變淡
	for(const Drop &d : drops) {
		const float a = std::min(1.0f, d.life / 10.0f);
		const ALLEGRO_COLOR ink = al_map_rgba_f(0.13f * a, 0.13f * a, 0.15f * a, a);
		al_draw_line(d.x, d.y, d.x - d.vx * 1.6, d.y - d.vy * 1.6, ink, static_cast<float>(d.r * 1.3));
		al_draw_filled_circle(d.x, d.y, static_cast<float>(d.r), ink);
	}
	// 打中的星星：8 條放射線，一開始最大，很快縮掉
	for(const Spark &s : sparks) {
		const float k = static_cast<float>(s.life) / SPARK_LIFE;
		const float r0 = 6, r1 = 10 + 16 * k;
		for(int i = 0; i < 8; ++i) {
			const float a = i * 0.785f + 0.2f, len = (i % 2) ? r1 * 0.6f : r1;
			const float x0 = s.x + std::cos(a) * r0, y0 = s.y + std::sin(a) * r0;
			const float x1 = s.x + std::cos(a) * len, y1 = s.y + std::sin(a) * len;
			al_draw_line(x0, y0, x1, y1, al_map_rgb(30, 30, 30), 5.5f);
			al_draw_line(x0, y0, x1, y1, al_map_rgb(255, 250, 225), 2.5f);
		}
	}
	// 碎片：最後 15 幀淡出（預乘 alpha：RGB 也要乘 a）
	for(const Piece &p : pieces) {
		const float a = std::min(1.0f, p.life / 15.0f);
		const double c = std::cos(p.angle), s = std::sin(p.angle);
		// 旋轉公式：(x, y) 轉 angle → (x cos − y sin, x sin + y cos)
		const float x1 = p.x + p.ax * c - p.ay * s, y1 = p.y + p.ax * s + p.ay * c;
		const float x2 = p.x + p.bx * c - p.by * s, y2 = p.y + p.bx * s + p.by * c;
		al_draw_line(x1, y1, x2, y2, al_map_rgba_f(0.2f * a, 0.2f * a, 0.2f * a, a), 2.5f);
	}
	FontCenter *FC = FontCenter::get_instance();
	for(const Pop &p : pops) {
		const int age = PERFECT_LIFE - p.life;
		// 1. 擴散的圈：0 → 40 px，越大越淡
		if(age < RING_FRAMES) {
			const float k = static_cast<float>(age) / RING_FRAMES;
			const float a = 1 - k;
			al_draw_circle(p.x, p.y, 8 + 32 * k, al_map_rgba_f(0.2f * a, 0.45f * a, 0.9f * a, a), 3);
		}
		// 2. 字：往上飄，最後 15 幀淡出
		const float a = std::min(1.0f, p.life / 15.0f);
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgba_f(0.15f * a, 0.35f * a, 0.85f * a, a),
			p.x, p.y - 40 - age * 0.6f, ALLEGRO_ALIGN_CENTRE, "PERFECT!");
	}
	for(const Word &w : words) {
		const int age = PERFECT_LIFE - w.life;
		const float a = std::min(1.0f, w.life / 15.0f);
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgba_f(w.r * a, w.g * a, w.b * a, a),
			w.x, w.y - age * 0.6f, ALLEGRO_ALIGN_CENTRE, w.msg.c_str());
	}
}

void Burst::clear() {
	pieces.clear();
	pops.clear();
	words.clear();
	drops.clear();
	sparks.clear();
}

int Burst::count() {
	return static_cast<int>(pieces.size() + pops.size() + words.size() + drops.size() + sparks.size());
}
