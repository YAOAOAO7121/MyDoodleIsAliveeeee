#include "Debug.h"
#include "../render/Render.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../player/Player.h"
#include "../enemy/ScribbleBug.h"
#include "../enemy/EraserMonster.h"
#include "../enemy/PaperPlane.h"
#include "../item/Item.h"
#include "../drawn/DrawnObject.h"
#include "../projectile/InkBullet.h"
#include "../terrain/Terrain.h"
#include "../shapes/Rectangle.h"
#include "../shapes/Circle.h"
#include "../level/Level.h"
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
	// Debug 的狀態：全遊戲只有一份，放在這個檔案裡（外面只能透過 Debug:: 的函式讀寫）
	bool enabled = false;
	bool god_mode = false;
	bool ink_mode = false;

	bool pressed(int key) {
		DataCenter *DC = DataCenter::get_instance();
		return DC->key_state[key] && !DC->prev_key_state[key];
	}

	// 滑鼠在「世界座標」的位置：螢幕座標 + 鏡頭
	double mouse_wx() { DataCenter *DC = DataCenter::get_instance(); return DC->mouse.x + DC->camera_x; }
	double mouse_wy() { DataCenter *DC = DataCenter::get_instance(); return DC->mouse.y + DC->camera_y; }

	// 依碰撞框的形狀畫出外框（矩形或圓形）
	void draw_shape(const Shape *s, ALLEGRO_COLOR c) {
		if(!s) return;
		if(s->getType() == ShapeType::RECTANGLE) {
			const Rectangle *r = static_cast<const Rectangle *>(s);
			al_draw_rectangle(r->x1, r->y1, r->x2, r->y2, c, 2);
		} else if(s->getType() == ShapeType::CIRCLE) {
			const Circle *ci = static_cast<const Circle *>(s);
			al_draw_circle(ci->x, ci->y, ci->r, c, 2);
		}
	}
}

namespace Debug {
	bool on() { return enabled; }
	bool god() { return enabled && god_mode; }          // Debug 關掉時作弊也一起失效
	bool infinite_ink() { return enabled && ink_mode; }

	void toggle() { enabled = !enabled; }

	Request update() {
		Request req;
		if(!enabled) return req;
		DataCenter *DC = DataCenter::get_instance();
		const double mx = mouse_wx(), my = mouse_wy();

		// 作弊
		if(pressed(ALLEGRO_KEY_G)) god_mode = !god_mode;
		if(pressed(ALLEGRO_KEY_I)) ink_mode = !ink_mode;
		if(pressed(ALLEGRO_KEY_H) && DC->player) DC->player->heal(99);
		if(pressed(ALLEGRO_KEY_U)) req.unlock_all = true;

		// 傳送：腳底放在滑鼠的位置
		if(pressed(ALLEGRO_KEY_T) && DC->player) DC->player->place_at(mx, my);

		// 生成敵人：巡邏範圍是滑鼠左右各 150 px，站到滑鼠下面的第一個表面上。
		// 滑鼠如果點在地面裡面，往下就找不到表面了（會掉出世界）→ 改成站到這一直線最上面的表面
		const double from = (Terrain::surface_below(mx, my) <= DC->world_h) ? my : -1e9;
		if(pressed(ALLEGRO_KEY_Z)) DC->enemies.push_back(std::make_unique<ScribbleBug>(mx, mx - 150, mx + 150, from));
		if(pressed(ALLEGRO_KEY_X)) DC->enemies.push_back(std::make_unique<EraserMonster>(mx, mx - 150, mx + 150, from));
		if(pressed(ALLEGRO_KEY_C)) DC->enemies.push_back(std::make_unique<PaperPlane>(mx, my));
		// 生成道具
		if(pressed(ALLEGRO_KEY_V)) DC->items.push_back(std::make_unique<Item>(ItemType::CHARCOAL, mx, my));
		if(pressed(ALLEGRO_KEY_B)) DC->items.push_back(std::make_unique<Item>(ItemType::WHITEOUT, mx, my));
		if(pressed(ALLEGRO_KEY_N)) DC->items.push_back(std::make_unique<Item>(ItemType::BOMB, mx, my));

		// 跳關：1～6
		for(int n = 1; n <= Level::COUNT && n <= 9; ++n)
			if(pressed(ALLEGRO_KEY_1 + n - 1)) req.stage = n;
		return req;
	}

	void draw_world() {
		if(!enabled) return;
		DataCenter *DC = DataCenter::get_instance();
		FontCenter *FC = FontCenter::get_instance();
		const double l = DC->camera_x, t = DC->camera_y;
		const double r = l + DC->window_width, b = t + DC->window_height;
		const double cell = Level::CELL;

		// 1. 格線：每 50 px 一條，跟關卡檔的一格一樣大，對照地圖字元很方便
		const ALLEGRO_COLOR grid = al_map_rgba(0, 120, 255, 40);
		for(double gx = std::floor(l / cell) * cell; gx <= r; gx += cell) al_draw_line(gx, t, gx, b, grid, 1);
		for(double gy = std::floor(t / cell) * cell; gy <= b; gy += cell) al_draw_line(l, gy, r, gy, grid, 1);
		// 欄、列編號：欄號寫在畫面上緣，列號寫在畫面左緣（避開 HUD：從第 3 列開始寫）
		ALLEGRO_FONT *f = FC->courier_new[FontSize::SMALL];
		const ALLEGRO_COLOR label = al_map_rgb(0, 90, 200);
		char buf[16];
		for(double gx = std::floor(l / cell) * cell; gx <= r; gx += cell) {
			std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(gx / cell));
			Text::draw(f, label, gx + 3, b - 22, 0, buf);
		}
		for(double gy = std::floor(t / cell) * cell; gy <= b; gy += cell) {
			std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(gy / cell));
			Text::draw(f, label, r - 28, gy + 3, 0, buf);
		}

		// 2. 碰撞框：一種東西一個顏色
		for(auto &tr : DC->terrain) draw_shape(tr->shape.get(), al_map_rgb(40, 90, 230));   // 地形：藍
		for(auto &d : DC->drawn)    draw_shape(d->shape.get(), al_map_rgb(150, 60, 200));   // 畫的物件：紫
		for(auto &e : DC->enemies)  draw_shape(e->shape.get(), al_map_rgb(230, 40, 40));    // 敵人：紅
		for(auto &it : DC->items)   draw_shape(it->shape.get(), al_map_rgb(220, 180, 0));   // 道具：黃
		for(auto &bu : DC->ink_bullets) draw_shape(bu->shape.get(), al_map_rgb(255, 130, 0)); // 子彈：橘
		if(DC->player) draw_shape(DC->player->shape.get(), al_map_rgb(20, 170, 60));       // 主角：綠

		// 3. 滑鼠所在的格子：框起來，並寫出欄、列（改地圖時很好用）
		const int col = static_cast<int>(std::floor(mouse_wx() / cell)), row = static_cast<int>(std::floor(mouse_wy() / cell));
		al_draw_rectangle(col * cell, row * cell, (col + 1) * cell, (row + 1) * cell, al_map_rgb(0, 90, 200), 2);
		std::snprintf(buf, sizeof(buf), "%d,%d", col, row);
		Text::draw(f, label, col * cell + 2, row * cell - 16, 0, buf);
	}

	void draw_screen() {
		if(!enabled) return;
		DataCenter *DC = DataCenter::get_instance();
		FontCenter *FC = FontCenter::get_instance();
		ALLEGRO_FONT *f = FC->courier_new[FontSize::SMALL];
		const char *lines[] = {
			"DEBUG (F1)",
			god_mode ? "G: god  [ON]" : "G: god",
			ink_mode ? "I: infinite ink  [ON]" : "I: infinite ink",
			"H: heal   U: unlock all",
			"T: teleport to mouse",
			"Z/X/C: bug/eraser/plane",
			"V/B/N: charcoal/whiteout/bomb",
			"1-6: go to stage",
		};
		const int n = sizeof(lines) / sizeof(lines[0]);
		const float lh = al_get_font_line_height(f) + 2;
		const float w = 260, h = lh * n + 12;
		const float x0 = DC->window_width - w - 10, y0 = DC->window_height - h - 40;
		al_draw_filled_rectangle(x0, y0, x0 + w, y0 + h, al_map_rgba(255, 255, 255, 200));
		al_draw_rectangle(x0, y0, x0 + w, y0 + h, al_map_rgb(0, 90, 200), 2);
		for(int i = 0; i < n; ++i)
			Text::draw(f, al_map_rgb(0, 60, 160), x0 + 8, y0 + 6 + i * lh, 0, lines[i]);
	}
}
