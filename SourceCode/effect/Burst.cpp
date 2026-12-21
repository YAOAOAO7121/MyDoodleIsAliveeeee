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

	std::vector<Piece> pieces;
	std::vector<Pop> pops;
	std::vector<Word> words;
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
	pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const Piece &p) { return p.life <= 0; }), pieces.end());
	pops.erase(std::remove_if(pops.begin(), pops.end(), [](const Pop &p) { return p.life <= 0; }), pops.end());
	words.erase(std::remove_if(words.begin(), words.end(), [](const Word &w) { return w.life <= 0; }), words.end());
}

void Burst::draw() {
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
}

int Burst::count() {
	return static_cast<int>(pieces.size() + pops.size() + words.size());
}
