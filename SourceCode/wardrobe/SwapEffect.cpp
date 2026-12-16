#include "SwapEffect.h"
#include "../data/DataCenter.h"
#include "../doodle/Sketch.h"
#include "../render/Render.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr int CRUMB_EVERY = 3;   // 擦的時候每 3 幀掉一顆橡皮屑
	ALLEGRO_COLOR eraser_pink() { return al_map_rgb(244, 160, 172); }
	ALLEGRO_COLOR pencil()      { return al_map_rgb(40, 40, 40); }

	// 用「世界座標」設定裁切範圍：裁切是以 backbuffer 的像素為單位，不吃鏡頭變換，
	// 所以要自己減掉鏡頭、再乘上基礎縮放 —— 這兩步交給 Render::clip_world（12/14 全螢幕之後）
	void clip_world(double l, double t, double r, double b) {
		Render::clip_world(l, t, r - l, b - t);
	}

	void unclip() {
		Render::reset_clip();
	}
}

void SwapEffect::start(std::shared_ptr<Doodle> t) {
	target = std::move(t);
	timer = 0;
	Sfx::play(Sfx::Id::SWAP_ERASE);   // 前半秒：橡皮擦把舊身體擦掉
}

bool SwapEffect::update() {
	if(done()) return false;
	++timer;
	if(timer == HALF) Sfx::play(Sfx::Id::SWAP_DRAW);   // 後半秒：鉛筆把新身體畫出來
	return timer == HALF;
}

void SwapEffect::draw() const {
	DataCenter *DC = DataCenter::get_instance();
	Player &p = *DC->player;   // 不是 const：要呼叫 p.draw()
	const double l = p.left(), r = p.right(), t = p.top(), b = p.bottom();
	const double w = r - l, h = b - t;
	const double PAD = 12;   // 角色的動畫（呼吸、搖擺）會稍微超出碰撞框，裁切範圍要留一點邊

	if(timer < HALF) {
		// ---- 前半段：擦掉舊的 ----
		const double k = static_cast<double>(timer) / HALF;   // 0 → 1：擦到多右邊
		const double front = l - PAD + (w + PAD * 2) * k;     // 擦到這裡：左邊已經沒了
		clip_world(front, t - PAD, r + PAD, b + PAD);
		p.draw();
		unclip();

		// 橡皮擦：在擦的地方上下來回搓（sin 讓它在頭頂和腳底之間擺動）
		const double ey = t + h * (0.5 + 0.45 * std::sin(timer * 0.9));
		al_draw_filled_rounded_rectangle(front - 12, ey - 9, front + 12, ey + 9, 4, 4, eraser_pink());
		al_draw_filled_rectangle(front - 5, ey - 10, front + 5, ey + 10, al_map_rgb(96, 142, 205));   // 紙套
		al_draw_rounded_rectangle(front - 12, ey - 9, front + 12, ey + 9, 4, 4, pencil(), 2);
	} else {
		// ---- 後半段：畫出新的 ----
		const double k = static_cast<double>(timer - HALF) / (FRAMES - HALF);   // 0 → 1：畫到多下面
		const double line = t - PAD + (h + PAD * 2) * k;
		clip_world(l - PAD, t - PAD, r + PAD, line);
		p.draw();
		unclip();

		if(timer < FRAMES) {
			// 鉛筆：筆尖在「畫到的那一條線」上左右來回，像真的在塗
			const double px = l + w * (0.5 + 0.5 * std::sin(timer * 0.8));
			const double py = std::min(line, b);
			al_draw_line(px + 4, py - 6, px + 22, py - 34, al_map_rgb(240, 196, 70), 7);   // 黃色筆桿
			al_draw_filled_triangle(px, py, px + 7, py - 4, px + 2, py - 10, al_map_rgb(225, 190, 140));   // 削過的木頭
			al_draw_filled_circle(px + 1, py - 1, 2, pencil());   // 筆芯
		}
	}

	// 橡皮屑：前半段每 3 幀掉一顆，從擦的位置往下掉，落到腳底就停住，最後一起淡出
	const int made = std::min(timer, HALF) / CRUMB_EVERY;
	const float fade = timer < HALF ? 1.0f : 1.0f - static_cast<float>(timer - HALF) / (FRAMES - HALF);
	for(int i = 0; i < made; ++i) {
		const int born = i * CRUMB_EVERY;
		const double age = timer - born;
		const double bx = l - PAD + (w + PAD * 2) * born / HALF + Sketch::noise(i, 1) * 8;
		const double by0 = t + h * (0.5 + 0.45 * std::sin(born * 0.9));
		const double cy = std::min(b - 2, by0 + 0.25 * age * age);   // 等加速往下掉，落地停住
		const double cx = bx + Sketch::noise(i, 2) * age * 0.6;      // 往左右散開一點
		const float a = fade;
		al_draw_filled_circle(cx, cy, 2.5f + Sketch::noise(i, 3),
			al_map_rgba_f(0.85f * a, 0.55f * a, 0.6f * a, a));   // 預乘 alpha
	}
}
