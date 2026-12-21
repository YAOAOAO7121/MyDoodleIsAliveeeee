#include "Wardrobe.h"
#include "../render/Render.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../doodle/Sketch.h"
#include "../effect/RedPen.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>

namespace {
	constexpr float CARD_W = 96, CARD_H = 150, CARD_GAP = 12;
	constexpr float CARD_Y = 200;      // 卡片上緣
	constexpr float THUMB = 70;        // 縮圖最大邊長（上面要留空間給 MAIN / NOW 標籤）
	constexpr float LIFT = 10;         // 選中的卡片往上浮多少
	constexpr int   FLASH_FRAMES = 40;

	ALLEGRO_COLOR paper()  { return al_map_rgb(250, 248, 240); }
	ALLEGRO_COLOR pencil() { return al_map_rgb(40, 40, 40); }
	ALLEGRO_COLOR white()  { return al_map_rgb(255, 255, 255); }

	bool pressed(int key) {
		DataCenter *DC = DataCenter::get_instance();
		return DC->key_state[key] && !DC->prev_key_state[key];   // 邊緣偵測：剛按下的那一幀
	}

	// 把一隻角色的縮圖畫在 (cx, cy) 為中心、邊長 box 的正方形裡，長寬比例不變
	void draw_thumb(const Doodle &d, float cx, float cy, float box, ALLEGRO_COLOR tint) {
		const float w = d.get_width(), h = d.get_height();
		const float s = std::min({ box / w, box / h, 1.5f });   // 太小的也不要放大超過 1.5 倍，線會變太粗
		al_draw_tinted_scaled_bitmap(d.get_bitmap(Sketch::seed()), tint,
			0, 0, w * Doodle::BAKE, h * Doodle::BAKE,   // 來源：整張圖（是 BAKE 倍大的）
			cx - w * s / 2, cy - h * s / 2, w * s, h * s, 0);
	}
}

void Wardrobe::open(const Roster &roster, const Doodle *wearing) {
	replace_mode = false;
	pending.reset();
	locked_flash = 0;
	cache_traits(roster);
	// 游標一開始停在「正在穿的那一隻」
	cursor = std::max(0, roster.index_of(wearing));
	DataCenter *DC = DataCenter::get_instance();
	last_mouse_x = DC->mouse.x;   // 記下打開時滑鼠在哪：沒動之前不讓滑鼠搶走游標
	last_mouse_y = DC->mouse.y;
}

void Wardrobe::open_replace(const Roster &roster, std::shared_ptr<Doodle> drawn) {
	replace_mode = true;
	pending = std::move(drawn);
	pending_traits = &ShapeClassifier::traits_of(ShapeClassifier::classify(pending->get_strokes()));
	locked_flash = 0;
	cache_traits(roster);
	cursor = 1;   // 第 0 隻是主角不能換，從第 1 隻開始
	DataCenter *DC = DataCenter::get_instance();
	last_mouse_x = DC->mouse.x;
	last_mouse_y = DC->mouse.y;
}

void Wardrobe::cache_traits(const Roster &roster) {
	traits.clear();
	for(int i = 0; i < roster.size(); ++i)
		traits.push_back(&ShapeClassifier::traits_of(ShapeClassifier::classify(roster.at(i)->get_strokes())));
}

int Wardrobe::card_count(const Roster &roster) const {
	return roster.size() + (replace_mode ? 0 : 2);
}

void Wardrobe::card_rect(int i, int n, float &x, float &y) const {
	// n 張卡片置中排成一排。收藏滿 6 隻 + 「+」+「HOME」= 8 張會比 800 寬：放不下就把間隔縮小（最少 2 px）
	const float W = DataCenter::get_instance()->window_width;
	float gap = CARD_GAP;
	if(n > 1 && n * CARD_W + (n - 1) * gap > W - 16) gap = std::max(2.0f, (W - 16 - n * CARD_W) / (n - 1));
	const float total = n * CARD_W + (n - 1) * gap;
	x = (W - total) / 2 + i * (CARD_W + gap);
	y = CARD_Y - (i == cursor ? LIFT : 0);
}

int Wardrobe::card_under_mouse(int n) const {
	DataCenter *DC = DataCenter::get_instance();
	for(int i = 0; i < n; ++i) {
		float x, y;
		card_rect(i, n, x, y);
		if(DC->mouse.x >= x && DC->mouse.x <= x + CARD_W && DC->mouse.y >= y && DC->mouse.y <= y + CARD_H)
			return i;
	}
	return -1;
}

Wardrobe::Action Wardrobe::update(const Roster &roster) {
	// 跟 Menu 一樣：判斷寫在 decide()，這裡只看結果發出聲音
	const int before = cursor;
	const Action a = decide(roster);
	switch(a) {
		case Action::NONE:
			if(locked_flash == FLASH_FRAMES) Sfx::play(Sfx::Id::UI_DENY);   // 這一幀剛點到上鎖的主角卡
			else if(cursor != before)        Sfx::play(Sfx::Id::UI_MOVE);
			break;
		case Action::CLOSE:
		case Action::DISCARD: Sfx::play(Sfx::Id::UI_BACK); break;
		default:              Sfx::play(Sfx::Id::UI_OK);   break;
	}
	return a;
}

Wardrobe::Action Wardrobe::decide(const Roster &roster) {
	DataCenter *DC = DataCenter::get_instance();
	const int n = card_count(roster);
	if(locked_flash > 0) --locked_flash;

	// 取消：一般模式回到關卡；替換模式 = 不換了（新畫的那隻丟掉）
	if(pressed(ALLEGRO_KEY_ESCAPE) || pressed(ALLEGRO_KEY_E))
		return replace_mode ? Action::DISCARD : Action::CLOSE;

	// 鍵盤：A / D（或左右鍵）移動游標，到底就停住
	if(pressed(ALLEGRO_KEY_A) || pressed(ALLEGRO_KEY_LEFT))  cursor = std::max(0, cursor - 1);
	if(pressed(ALLEGRO_KEY_D) || pressed(ALLEGRO_KEY_RIGHT)) cursor = std::min(n - 1, cursor + 1);

	// 滑鼠：有移動才跟著滑鼠選（否則滑鼠停在某張卡上不動，鍵盤就永遠選不到別張）
	const int hover = card_under_mouse(n);
	if((DC->mouse.x != last_mouse_x || DC->mouse.y != last_mouse_y) && hover >= 0) cursor = hover;
	last_mouse_x = DC->mouse.x;
	last_mouse_y = DC->mouse.y;

	if(pressed(ALLEGRO_KEY_ENTER) || pressed(ALLEGRO_KEY_SPACE))
		return confirm(roster);
	// 左鍵點卡片 = 選它 + 確定
	if(DC->mouse_state[1] && !DC->prev_mouse_state[1] && hover >= 0) {
		cursor = hover;
		return confirm(roster);
	}
	return Action::NONE;
}

Wardrobe::Action Wardrobe::confirm(const Roster &roster) {
	if(replace_mode) {
		if(cursor == 0) {          // 主角不能被換掉：鎖頭閃一下，留在選單裡
			locked_flash = FLASH_FRAMES;
			return Action::NONE;
		}
		return Action::REPLACE;
	}
	if(is_new_card(roster, cursor))  return Action::DRAW_NEW;
	if(is_home_card(roster, cursor)) return Action::FROM_HOME;
	return Action::WEAR;
}

void Wardrobe::draw(const Roster &roster, const Doodle *wearing) const {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float W = DC->window_width, H = DC->window_height;
	const int n = card_count(roster);

	// 1. 把後面的關卡壓暗：世界是停住的，只是被蓋在選單底下（夠暗，HUD 的字才不會跟選單的字疊在一起）
	al_draw_filled_rectangle(0, 0, W, H, al_map_rgba(0, 0, 0, 205));

	// 2. 標題
	if(replace_mode) {
		Sketch::text(FC->caviar_dreams[FontSize::LARGE], white(), W / 2, 60, ALLEGRO_ALIGN_CENTRE, "Collection full!");
		Sketch::text(FC->courier_new[FontSize::MEDIUM], white(), W / 2, 112, ALLEGRO_ALIGN_CENTRE,
			"Pick one to replace");
	} else {
		Sketch::text(FC->caviar_dreams[FontSize::LARGE], white(), W / 2, 60, ALLEGRO_ALIGN_CENTRE, "REDRAW STATION");
		char count[32];
		std::snprintf(count, sizeof(count), "Collection %d / %d", roster.size(), Roster::MAX);
		Sketch::text(FC->courier_new[FontSize::MEDIUM], white(), W / 2, 112, ALLEGRO_ALIGN_CENTRE, count);
	}

	// 3. 卡片
	for(int i = 0; i < n; ++i) {
		float x, y;
		card_rect(i, n, x, y);
		const bool sel = (i == cursor);
		const float cx = x + CARD_W / 2;

		if(is_home_card(roster, i)) {
			// 「HOME」：一間小房子（方框 + 三角形屋頂 + 門），跟「+」一樣是虛線框
			const ALLEGRO_COLOR c = sel ? white() : al_map_rgb(200, 200, 200);
			for(float k = 0; k < CARD_W; k += 12) {
				al_draw_line(x + k, y, x + std::min(k + 7, CARD_W), y, c, 2);
				al_draw_line(x + k, y + CARD_H, x + std::min(k + 7, CARD_W), y + CARD_H, c, 2);
			}
			for(float k = 0; k < CARD_H; k += 12) {
				al_draw_line(x, y + k, x, y + std::min(k + 7, CARD_H), c, 2);
				al_draw_line(x + CARD_W, y + k, x + CARD_W, y + std::min(k + 7, CARD_H), c, 2);
			}
			al_draw_triangle(cx - 26, y + 52, cx + 26, y + 52, cx, y + 28, c, 3);
			al_draw_rectangle(cx - 20, y + 52, cx + 20, y + 84, c, 3);
			al_draw_rectangle(cx - 6, y + 66, cx + 6, y + 84, c, 2);
			Text::draw(FC->courier_new[FontSize::MEDIUM], c, cx, y + 98, ALLEGRO_ALIGN_CENTRE, "HOME");
			continue;
		}
		if(is_new_card(roster, i)) {
			// 「+ 畫新的」：虛線框，沒有底色，看起來像一張還沒用的空白卡
			const ALLEGRO_COLOR c = sel ? white() : al_map_rgb(200, 200, 200);
			for(float k = 0; k < CARD_W; k += 12) {
				al_draw_line(x + k, y, x + std::min(k + 7, CARD_W), y, c, 2);
				al_draw_line(x + k, y + CARD_H, x + std::min(k + 7, CARD_W), y + CARD_H, c, 2);
			}
			for(float k = 0; k < CARD_H; k += 12) {
				al_draw_line(x, y + k, x, y + std::min(k + 7, CARD_H), c, 2);
				al_draw_line(x + CARD_W, y + k, x + CARD_W, y + std::min(k + 7, CARD_H), c, 2);
			}
			al_draw_line(cx - 18, y + 58, cx + 18, y + 58, c, 4);
			al_draw_line(cx, y + 40, cx, y + 76, c, 4);
			Text::draw(FC->courier_new[FontSize::MEDIUM], c, cx, y + 98, ALLEGRO_ALIGN_CENTRE, "NEW");
			continue;
		}

		const Doodle &d = *roster.at(i);
		const bool locked = replace_mode && i == 0;
		// 卡片：紙的顏色 + 鉛筆框。被鎖住的主角卡片是灰的
		al_draw_filled_rounded_rectangle(x, y, x + CARD_W, y + CARD_H, 6, 6,
			locked ? al_map_rgb(170, 168, 160) : paper());
		al_draw_rounded_rectangle(x, y, x + CARD_W, y + CARD_H, 6, 6, pencil(), 2);
		draw_thumb(d, cx, y + 58, THUMB, locked ? al_map_rgb(150, 150, 150) : white());
		Text::draw(FC->courier_new[FontSize::MEDIUM], pencil(), cx, y + 100, ALLEGRO_ALIGN_CENTRE, traits[i]->name);
		char hp[16];
		std::snprintf(hp, sizeof(hp), "HP %d", traits[i]->hp_max);
		Text::draw(FC->courier_new[FontSize::SMALL], pencil(), cx, y + 126, ALLEGRO_ALIGN_CENTRE, hp);

		// 小標籤：正在穿的、主角
		// 正在穿的：左上角一個綠色的勾（12/21：原本寫 NOW，換成比較寬的手寫字型後會跟 MAIN 撞在一起）
		if(&d == wearing) {
			const ALLEGRO_COLOR green = al_map_rgb(40, 140, 90);
			al_draw_line(x + 9, y + 18, x + 15, y + 25, green, 3.5f);
			al_draw_line(x + 15, y + 25, x + 27, y + 9, green, 3.5f);
		}
		if(i == 0) {
			const ALLEGRO_COLOR c = (locked && (locked_flash / 5) % 2 == 1) ? RedPen::color() : pencil();
			Text::draw(FC->courier_new[FontSize::SMALL], c, x + CARD_W - 6, y + 6, ALLEGRO_ALIGN_RIGHT,
				locked ? "LOCKED" : "MAIN");
		}
	}

	// 4. 選中的那張：用紅筆圈起來（跟考卷的批改同一支筆）
	if(n > 0) {
		float x, y;
		card_rect(cursor, n, x, y);
		al_draw_rounded_rectangle(x - 5, y - 5, x + CARD_W + 5, y + CARD_H + 5, 9, 9, RedPen::color(), 3);
	}

	// 5. 說明：選中的是哪種體型、能力如何
	const float info_y = CARD_Y + CARD_H + 28;
	if(replace_mode && locked_flash > 0) {
		Sketch::text(FC->courier_new[FontSize::MEDIUM], RedPen::color(), W / 2, info_y, ALLEGRO_ALIGN_CENTRE,
			"Your first doodle can't be replaced");
	} else if(is_home_card(roster, cursor)) {
		Sketch::text(FC->courier_new[FontSize::MEDIUM], white(), W / 2, info_y, ALLEGRO_ALIGN_CENTRE,
			"Bring a doodle from your home");
	} else if(is_new_card(roster, cursor)) {
		Sketch::text(FC->courier_new[FontSize::MEDIUM], white(), W / 2, info_y, ALLEGRO_ALIGN_CENTRE,
			roster.full() ? "Draw a new body (you'll pick one to replace)" : "Draw a new body");
	} else if(cursor < roster.size()) {
		const DoodleTraits &t = *traits[cursor];
		char stats[96];
		std::snprintf(stats, sizeof(stats), "%s  -  %s", t.name, t.desc);
		Sketch::text(FC->courier_new[FontSize::MEDIUM], white(), W / 2, info_y, ALLEGRO_ALIGN_CENTRE, stats);
		std::snprintf(stats, sizeof(stats), "speed %.1f   jump %.0f   HP %d   damage %d",
			t.move_speed, t.jump_speed, t.hp_max, t.bullet_damage);
		Text::draw(FC->courier_new[FontSize::MEDIUM], al_map_rgb(210, 210, 210), W / 2, info_y + 36,
			ALLEGRO_ALIGN_CENTRE, stats);
	}

	// 6. 替換模式：右上角放「新畫的那一隻」，讓玩家邊看邊決定要換掉誰
	if(replace_mode && pending) {
		const float bx = W - 120, by = 30;
		al_draw_filled_rounded_rectangle(bx, by, bx + 96, by + 110, 6, 6, paper());
		al_draw_rounded_rectangle(bx, by, bx + 96, by + 110, 6, 6, pencil(), 2);
		draw_thumb(*pending, bx + 48, by + 48, 70, white());
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(40, 130, 90), bx + 48, by + 90,
			ALLEGRO_ALIGN_CENTRE, pending_traits->name);
		Text::draw(FC->courier_new[FontSize::SMALL], white(), bx + 48, by + 114, ALLEGRO_ALIGN_CENTRE, "your new doodle");
	}

	// 7. 操作說明
	Text::draw(FC->courier_new[FontSize::MEDIUM], al_map_rgb(220, 220, 220), W / 2, H - 50, ALLEGRO_ALIGN_CENTRE,
		replace_mode ? "A/D: choose   ENTER: replace   ESC: throw new one away"
		             : "A/D: choose   ENTER: wear   E/ESC: back");
}
