#include "Menu.h"
#include "../data/DataCenter.h"
#include "../doodle/Sketch.h"
#include "../audio/Sfx.h"
#include <allegro5/allegro.h>

namespace {
	constexpr float ITEM_HALF_W = 170;   // 每一項可以點的範圍：左右各 170 px
	constexpr float ITEM_HALF_H = 22;

	bool pressed(int key) {
		DataCenter *DC = DataCenter::get_instance();
		return DC->key_state[key] && !DC->prev_key_state[key];   // 邊緣偵測：剛按下的那一幀
	}
}

void Menu::set(const std::vector<std::string> &l, float x, float y, float g) {
	labels = l;
	adjustable.assign(l.size(), false);
	cx = x; top = y; gap = g;
	sel = 0;
	adj = 0;
	DataCenter *DC = DataCenter::get_instance();
	last_mx = DC->mouse.x;   // 剛打開選單時，滑鼠停在哪都不算「移上去」
	last_my = DC->mouse.y;
}

bool Menu::hit(int i, double mx, double my) const {
	const float y = top + i * gap;
	return mx > cx - ITEM_HALF_W && mx < cx + ITEM_HALF_W && my > y - ITEM_HALF_H && my < y + ITEM_HALF_H;
}

int Menu::update() {
	// 真正的判斷在 pick() 裡；這裡只負責「發出聲音」。
	// 為什麼拆開？pick() 裡有好幾個 return，如果在每個 return 前面都加一行播音效，很容易漏掉一個。
	// 包一層之後，只要看結果：選了 → 確定音、調了音量 → 喀、游標換了 → 喀
	const int before = sel;
	const int choice = pick();
	if(choice >= 0)        Sfx::play(Sfx::Id::UI_OK);
	else if(adj != 0)      Sfx::play(Sfx::Id::UI_MOVE);
	else if(sel != before) Sfx::play(Sfx::Id::UI_MOVE);
	return choice;
}

int Menu::pick() {
	DataCenter *DC = DataCenter::get_instance();
	const int n = static_cast<int>(labels.size());
	adj = 0;
	if(n == 0) return -1;

	// 鍵盤：上下移動（% n 讓它從最後一項再往下會繞回第一項）
	if(pressed(ALLEGRO_KEY_W) || pressed(ALLEGRO_KEY_UP))   sel = (sel + n - 1) % n;
	if(pressed(ALLEGRO_KEY_S) || pressed(ALLEGRO_KEY_DOWN)) sel = (sel + 1) % n;
	if(pressed(ALLEGRO_KEY_A) || pressed(ALLEGRO_KEY_LEFT))  adj = -1;
	if(pressed(ALLEGRO_KEY_D) || pressed(ALLEGRO_KEY_RIGHT)) adj = +1;

	// 滑鼠：有移動才跟著換選取
	const double mx = DC->mouse.x, my = DC->mouse.y;
	if(mx != last_mx || my != last_my) {
		for(int i = 0; i < n; ++i) if(hit(i, mx, my)) sel = i;
		last_mx = mx; last_my = my;
	}
	if(DC->mouse_state[1] && !DC->prev_mouse_state[1]) {
		for(int i = 0; i < n; ++i) {
			if(!hit(i, mx, my)) continue;
			sel = i;
			// 可調整的項目：點在左邊／右邊 = 往左／往右調；一般項目就是「選擇」
			if(adjustable[i]) {
				adj = (mx < cx) ? -1 : +1;
				return -1;
			}
			return i;
		}
	}
	if(pressed(ALLEGRO_KEY_ENTER) || pressed(ALLEGRO_KEY_SPACE)) return sel;
	return -1;
}

void Menu::draw(ALLEGRO_FONT *font, ALLEGRO_COLOR color) const {
	for(int i = 0; i < static_cast<int>(labels.size()); ++i) {
		const float y = top + i * gap;
		const int th = al_get_font_line_height(font);
		Sketch::text(font, color, cx, y - th / 2.0f, ALLEGRO_ALIGN_CENTRE, labels[i].c_str());
		if(i == sel) {
			// 選到的那一項：鉛筆框起來
			const float w = al_get_text_width(font, labels[i].c_str()) / 2.0f + 24;
			Sketch::rect(cx - w, y - ITEM_HALF_H, w * 2, ITEM_HALF_H * 2);
		}
	}
}
