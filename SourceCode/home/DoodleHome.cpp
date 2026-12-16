#include "DoodleHome.h"
#include "../save/SaveBook.h"
#include "../render/Render.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../doodle/Sketch.h"
#include "../effect/RedPen.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr double WALL_MARGIN = 30;     // 左右牆離畫面邊緣多遠
	constexpr double FLOOR_FROM_BOTTOM = 160;   // 地板離畫面底部多高（下面要放按鈕）
	constexpr double DOOR_FROM_WALL = 45;  // 門的中心離右牆多遠
	constexpr float  DOOR_HALF_W = 32, DOOR_H = 132;
	constexpr int    DOOR_FRAMES = 15;     // 開門／關門的動畫幾幀
	constexpr float  BTN_W = 200, BTN_H = 44, BTN_GAP = 24;

	ALLEGRO_COLOR pencil() { return al_map_rgb(40, 40, 40); }
	ALLEGRO_COLOR paper()  { return al_map_rgb(250, 248, 240); }
	ALLEGRO_COLOR gray()   { return al_map_rgb(150, 150, 150); }

	constexpr double MIN_STROKE = 12;      // 裝潢模式：比這短的一筆（不小心點一下）不算
	constexpr int    LABEL_FRAMES = 60;
	constexpr int    FULL_FLASH = 120;
	constexpr double LADDER_REACH = 30;    // 梯子頂端離架子多近，就算「接到」那個架子

	double clamp(double v, double lo, double hi) { return std::max(lo, std::min(v, hi)); }
	double sign(double v) { return v < 0 ? -1.0 : 1.0; }

	bool pressed(int key) {
		DataCenter *DC = DataCenter::get_instance();
		return DC->key_state[key] && !DC->prev_key_state[key];
	}
}

const char *const DoodleHome::ROOM_FILE = "./room.txt";

Pet::Room DoodleHome::room() const {
	DataCenter *DC = DataCenter::get_instance();
	const double right = DC->window_width - WALL_MARGIN;
	Pet::Room r{ WALL_MARGIN, right, DC->window_height - FLOOR_FROM_BOTTOM, right - DOOR_FROM_WALL };
	// 家具 → 住戶看得懂的東西。順序跟 furniture 一樣（第 k 個面 = 第 k 個「架子或床」），
	// 住戶在第幾個面上彈了一下，就能反查是哪一張床（彈簧壓下去的動畫）
	for(const Furniture &f : furniture) {
		if(f.kind == Furniture::Kind::SHELF) r.surfaces.push_back({ f.x0, f.x1, f.y, false });
		if(f.kind == Furniture::Kind::BED)   r.surfaces.push_back({ f.x0, f.x1, f.y, true });
		if(f.kind == Furniture::Kind::BALL)  r.balls.push_back({ f.bx, f.by, f.r });
	}
	// 梯子：頂端附近有架子的話就「接」上去（頂端對齊架子），住戶才爬得上去
	for(const Furniture &f : furniture) {
		if(f.kind != Furniture::Kind::LADDER) continue;
		Pet::Ladder L{ f.x0, f.y, f.bottom, -1 };
		double best = LADDER_REACH;
		for(size_t i = 0; i < r.surfaces.size(); ++i) {
			const Pet::Surface &s = r.surfaces[i];
			const double d = std::fabs(s.y - f.y);
			if(!s.bouncy && d <= best && f.x0 >= s.x0 - 25 && f.x0 <= s.x1 + 25) { best = d; L.shelf = static_cast<int>(i); L.top = s.y; }
		}
		r.ladders.push_back(L);
	}
	return r;
}

void DoodleHome::open(const SaveBook &book, Mode m, std::shared_ptr<Doodle> nc) {
	mode = m;
	pets.clear();
	newcomer.reset();
	selected = press_idx = leaving_slot = out_slot = -1;
	confirming = dragging = false;
	out_doodle.reset();
	door_open = 0;
	press_ball = -1;
	decorating = pen_was_down = false;
	pen.cancel();
	labels.clear();
	crumbs.clear();
	full_flash = 0;
	load_room();

	// 住戶在門的左邊平均排開，一進門就看得到每一隻
	const Pet::Room r = room();
	std::vector<int> filled;
	for(int i = 0; i < SaveBook::SLOTS; ++i)
		if(!book.empty(i)) filled.push_back(i);
	const double lo = r.left + 60, hi = r.door_x - 80;
	for(size_t k = 0; k < filled.size(); ++k) {
		const double x = lo + (k + 0.5) * (hi - lo) / filled.size();
		pets.emplace_back(book.at(filled[k]), filled[k], x, r.floor);
	}
	if(mode == Mode::MOVE_IN && nc) {
		newcomer = std::make_unique<Pet>(nc, -1, r.door_x, r.floor);   // slot = -1：還沒有自己的格子
		newcomer->wait_at_door(r.door_x);
	}
}

bool DoodleHome::busy() const {
	return leaving_slot >= 0 || (newcomer && newcomer->get_state() == Pet::State::ENTER);
}

// ───────────────────────── 每幀 ─────────────────────────

DoodleHome::Action DoodleHome::update() {
	DataCenter *DC = DataCenter::get_instance();
	++frame;
	const Pet::Room r = room();
	const double mx = DC->mouse.x, my = DC->mouse.y;
	const bool ldown = DC->mouse_state[1];
	const bool lpress = ldown && !DC->prev_mouse_state[1];
	const bool lrelease = !ldown && DC->prev_mouse_state[1];
	const bool rpress = DC->mouse_state[2] && !DC->prev_mouse_state[2];

	// 門：有人要出去、有人在門口等的時候打開
	const bool want_open = leaving_slot >= 0 || newcomer != nullptr;
	const int door_before = door_open;
	door_open = std::max(0, std::min(DOOR_FRAMES, door_open + (want_open ? 1 : -1)));
	if(door_before == 0 && door_open > 0) Sfx::play(Sfx::Id::DOOR_OPEN, 1.0f, 0.4f);   // 門在右邊：聲音偏右
	if(door_before > 0 && door_open == 0) Sfx::play(Sfx::Id::DOOR_CLOSE, 1.0f, 0.4f);

	for(Pet &p : pets) p.update(r);
	if(newcomer) newcomer->update(r);
	for(Furniture &f : furniture) f.update(r);   // 只有球會動
	// 住戶在床上彈了一下 → 那張床的彈簧壓一下。第 k 個面 = furniture 裡第 k 個「架子或床」
	for(const Pet &p : pets) {
		if(p.bounced_on() < 0) continue;
		int k = 0;
		for(Furniture &f : furniture) {
			if(f.kind != Furniture::Kind::SHELF && f.kind != Furniture::Kind::BED) continue;
			if(k++ == p.bounced_on()) { f.squash_bed(); break; }
		}
	}
	for(Label &l : labels) { --l.timer; l.y -= 0.6; }
	labels.erase(std::remove_if(labels.begin(), labels.end(), [](const Label &l) { return l.timer <= 0; }), labels.end());
	for(Crumb &c : crumbs) { c.vy += 0.3; c.x += c.vx; c.y = std::min(r.floor, c.y + c.vy); --c.life; }
	crumbs.erase(std::remove_if(crumbs.begin(), crumbs.end(), [](const Crumb &c) { return c.life <= 0; }), crumbs.end());
	if(full_flash > 0) --full_flash;
	update_social(r);

	// 1. 有人走出門了
	for(size_t i = 0; i < pets.size(); ++i) {
		if(pets[i].get_state() != Pet::State::GONE) continue;
		const int slot = pets[i].get_slot();
		pets.erase(pets.begin() + i);
		selected = -1;
		leaving_slot = -1;
		if(mode == Mode::MOVE_IN && newcomer) {
			// 空出一格了：新的搬進那一格，從門口走到房間中間
			newcomer->set_slot(slot);
			newcomer->enter((r.left + r.door_x) / 2);
			return Action::NONE;
		}
		out_slot = slot;
		return Action::RELEASED;
	}
	// 2. 新的走進來、站好了
	if(newcomer && newcomer->get_slot() >= 0 && newcomer->get_state() == Pet::State::IDLE) {
		out_slot = newcomer->get_slot();
		out_doodle = newcomer->get_doodle();
		return Action::MOVED_IN;
	}
	if(busy()) return Action::NONE;   // 走出門、搬進來的動畫播完之前不能操作
	if(decorating) return update_decorating(mx, my, ldown, lpress, rpress);

	// 3. 「確定要放生嗎？」框開著：只處理框裡的兩個按鈕
	if(confirming) {
		if(pressed(ALLEGRO_KEY_Y) || pressed(ALLEGRO_KEY_ENTER)) return press(Btn::YES);
		if(pressed(ALLEGRO_KEY_N) || pressed(ALLEGRO_KEY_ESCAPE)) return press(Btn::NO);
		Btn id;
		if(lpress && button_at(mx, my, id)) return press(id);
		return Action::NONE;
	}

	// 4. 鍵盤
	if(pressed(ALLEGRO_KEY_ESCAPE)) return press(mode == Mode::MOVE_IN ? Btn::REJECT : Btn::BACK);
	if(pressed(ALLEGRO_KEY_ENTER) || pressed(ALLEGRO_KEY_SPACE)) {
		if(mode == Mode::BROWSE) return press(Btn::ADVENTURE);
		if(mode == Mode::PICK)   return press(Btn::TAKE);
	}
	if((pressed(ALLEGRO_KEY_X) || pressed(ALLEGRO_KEY_DELETE)) && mode != Mode::PICK) return press(Btn::RELEASE);
	if(pressed(ALLEGRO_KEY_TAB) && mode == Mode::BROWSE) return press(Btn::DECORATE);
	if(pressed(ALLEGRO_KEY_LEFT) || pressed(ALLEGRO_KEY_A))  select_step(-1);
	if(pressed(ALLEGRO_KEY_RIGHT) || pressed(ALLEGRO_KEY_D)) select_step(1);

	// 5. 滑鼠左鍵：按下 → 判斷是按鈕、住戶、還是空地
	if(lpress) {
		Btn id;
		if(button_at(mx, my, id)) return press(id);
		const int idx = pet_at(mx, my);
		const int ball = idx < 0 ? ball_at(mx, my) : -1;   // 住戶優先：球跟住戶疊在一起時，抓的是住戶
		if(idx >= 0 || ball >= 0) {
			press_idx = idx;
			press_ball = ball;
			press_x = mx; press_y = my;
			dragging = false;
			hist_n = 0;
		} else {
			selected = -1;   // 點空地：取消選取
		}
	}
	if(press_ball >= 0 && press_ball < static_cast<int>(furniture.size())) {
		// 球：跟抓住戶同一套「點 vs 拖」的判斷和甩的速度
		Furniture &b = furniture[press_ball];
		if(ldown) {
			if(hist_n == HISTORY) { std::copy(hist_x + 1, hist_x + HISTORY, hist_x); std::copy(hist_y + 1, hist_y + HISTORY, hist_y); --hist_n; }
			hist_x[hist_n] = mx; hist_y[hist_n] = my; ++hist_n;
			if(!dragging && std::hypot(mx - press_x, my - press_y) > CLICK_MOVE) { dragging = true; b.grab(press_x, press_y); }
			if(dragging) b.drag_to(mx, my);
		} else {
			const int n = std::max(1, hist_n - 1);
			if(dragging) b.release((hist_x[hist_n - 1] - hist_x[0]) / n, (hist_y[hist_n - 1] - hist_y[0]) / n);
			else         b.kick(std::uniform_real_distribution<double>(-2, 2)(rng), -8);   // 點一下：往上踢一下
			b.rally = 0;
			press_ball = -1;
			dragging = false;
		}
	}
	if(press_idx >= 0 && ldown) {
		// 記住最近 HISTORY 幀的滑鼠位置（最舊的在 [0]）：放開時用來算甩的速度
		if(hist_n == HISTORY) { std::copy(hist_x + 1, hist_x + HISTORY, hist_x); std::copy(hist_y + 1, hist_y + HISTORY, hist_y); --hist_n; }
		hist_x[hist_n] = mx; hist_y[hist_n] = my; ++hist_n;
		// 移動超過 CLICK_MOVE 才算拖曳：手會抖，按下去的時候滑鼠難免動一兩 px，不能一動就當成抓起來
		if(!dragging && std::hypot(mx - press_x, my - press_y) > CLICK_MOVE) {
			dragging = true;
			pets[press_idx].grab(press_x, press_y);
		}
		if(dragging) pets[press_idx].drag_to(mx, my);
	}
	if(press_idx >= 0 && lrelease) {
		if(dragging) {
			// 甩的速度 = 最近幾幀平均每幀移動多少
			const int n = std::max(1, hist_n - 1);
			pets[press_idx].throw_with((hist_x[hist_n - 1] - hist_x[0]) / n, (hist_y[hist_n - 1] - hist_y[0]) / n);
			if(std::hypot(hist_x[hist_n - 1] - hist_x[0], hist_y[hist_n - 1] - hist_y[0]) / n > 6)
				Sfx::play(Sfx::Id::PET_THROW);   // 甩得夠用力才有「咻」；輕輕放下不用
		} else {
			pets[press_idx].poke();   // 沒拖曳 = 點一下：跳起來冒氣泡
		}
		selected = press_idx;         // 點或丟都會選中牠
		press_idx = -1;
		dragging = false;
	}

	// 6. 右鍵：全部過來（吹口哨）
	if(rpress) {
		Sfx::play(Sfx::Id::WHISTLE);
		gather(mx);
	}

	// 7. 游標靠近：停下來看游標、冒「!」（正在抓的那隻、按著滑鼠的時候不算）
	for(size_t i = 0; i < pets.size(); ++i) {
		Pet &p = pets[i];
		const bool near = std::hypot(mx - p.get_x(), my - p.center_y()) < NOTICE_RANGE;
		if(near && !ldown && static_cast<int>(i) != press_idx) p.notice(mx);
		else if(!near) p.forget_cursor();
	}
	return Action::NONE;
}

DoodleHome::Action DoodleHome::press(Btn id) {
	const bool has_sel = selected >= 0 && selected < static_cast<int>(pets.size());
	// 按鈕的聲音：要選一隻才能按的按鈕（冒險、帶走、放生）沒選就「叭」；返回、不要、No 是「往回」的聲音
	const bool needs_sel = (id == Btn::ADVENTURE || id == Btn::TAKE || id == Btn::RELEASE);
	if(needs_sel && !has_sel)                                       Sfx::play(Sfx::Id::UI_DENY);
	else if(id == Btn::BACK || id == Btn::REJECT || id == Btn::NO || id == Btn::DONE) Sfx::play(Sfx::Id::UI_BACK);
	else                                                            Sfx::play(Sfx::Id::UI_OK);
	switch(id) {
		case Btn::ADVENTURE:
		case Btn::TAKE:
			if(!has_sel) return Action::NONE;
			out_slot = pets[selected].get_slot();
			out_doodle = pets[selected].get_doodle();
			return (id == Btn::ADVENTURE) ? Action::ADVENTURE : Action::PICK;
		case Btn::RELEASE:
			if(has_sel) confirming = true;   // 先問一次，不會手滑就放生
			return Action::NONE;
		case Btn::BACK:   return Action::BACK;
		case Btn::REJECT: return Action::REJECT;
		case Btn::YES:
			confirming = false;
			start_release();
			return Action::NONE;
		case Btn::NO:
			confirming = false;
			return Action::NONE;
		case Btn::DECORATE:
			decorating = true;
			selected = press_idx = press_ball = -1;   // 抓著的東西放下
			dragging = pen_was_down = false;
			pen.cancel();
			return Action::NONE;
		case Btn::DONE:
			decorating = false;
			pen.cancel();
			save_room();          // 其實每畫一件、擦一件都存過了；離開時再存一次比較安心
			return Action::NONE;
	}
	return Action::NONE;
}

void DoodleHome::start_release() {
	if(selected < 0 || selected >= static_cast<int>(pets.size())) return;
	leaving_slot = pets[selected].get_slot();
	pets[selected].leave();
	// 搬家模式：新的站在門口，先往房間裡讓一步，要走的那隻才出得去（不然兩隻疊在門口）
	if(newcomer) newcomer->step_aside(room().door_x - 100);
	press_idx = -1;
	dragging = false;
}

int DoodleHome::pet_at(double mx, double my) const {
	// 後面的畫在上面（draw 的順序），所以從後面找：點到的是「看起來在最上面」的那一隻
	for(int i = static_cast<int>(pets.size()) - 1; i >= 0; --i)
		if(pets[i].can_interact() && pets[i].contains(mx, my)) return i;
	return -1;
}

void DoodleHome::gather(double mx) {
	const Pet::Room r = room();
	// 能過來的：不在空中、沒被抓著、沒在走出門
	std::vector<int> who;
	for(size_t i = 0; i < pets.size(); ++i) {
		const Pet::State s = pets[i].get_state();
		if(pets[i].can_interact() && s != Pet::State::AIR && s != Pet::State::HELD) who.push_back(static_cast<int>(i));
	}
	if(who.empty()) return;
	// 照現在左右的順序排：左邊的站左邊，大家才不會互相穿過去
	std::sort(who.begin(), who.end(), [this](int a, int b) { return pets[a].get_x() < pets[b].get_x(); });
	const double span = (who.size() - 1) * GATHER_GAP;
	const double lo = r.left + 50, hi = r.right - 50;
	const double start = std::max(lo, std::min(mx - span / 2, hi - span));   // 整排不要超出房間
	for(size_t k = 0; k < who.size(); ++k)
		pets[who[k]].call_to(start + k * GATHER_GAP);
}

void DoodleHome::select_step(int dir) {
	if(pets.empty()) return;
	// 照畫面上的左右順序，不是照存檔的格子順序（住戶會亂走）
	std::vector<int> order(pets.size());
	for(size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
	std::sort(order.begin(), order.end(), [this](int a, int b) { return pets[a].get_x() < pets[b].get_x(); });
	int pos = -1;
	for(size_t k = 0; k < order.size(); ++k) if(order[k] == selected) pos = static_cast<int>(k);
	if(pos < 0) pos = (dir > 0) ? 0 : static_cast<int>(order.size()) - 1;   // 還沒選：從最左／最右開始
	else pos = std::max(0, std::min(static_cast<int>(order.size()) - 1, pos + dir));
	if(order[pos] != selected) Sfx::play(Sfx::Id::UI_MOVE);
	selected = order[pos];
}

// ───────────────────────── 按鈕 ─────────────────────────

std::vector<DoodleHome::Button> DoodleHome::buttons() const {
	DataCenter *DC = DataCenter::get_instance();
	const float W = DC->window_width, H = DC->window_height;
	const bool has_sel = selected >= 0;
	std::vector<Button> list;
	float y = H - 66;
	if(confirming) {
		list = { { Btn::YES, "Yes, release", true }, { Btn::NO, "No", true } };
		y = H / 2 + 22;
	} else if(decorating) {
		list = { { Btn::DONE, "Done", true } };
	} else if(mode == Mode::BROWSE) {
		if(!pets.empty())
			list = { { Btn::ADVENTURE, "Adventure!", has_sel }, { Btn::RELEASE, "Release", has_sel } };
		list.push_back({ Btn::DECORATE, "Decorate", true });
		list.push_back({ Btn::BACK, "Back", true });
	} else if(mode == Mode::PICK) {
		list = { { Btn::TAKE, "Take along", has_sel }, { Btn::BACK, "Back", true } };
	} else {
		list = { { Btn::RELEASE, "Release", has_sel }, { Btn::REJECT, "Don't keep it", true } };
	}
	// 一排置中。4 個按鈕放不下 800 寬：按鈕自動變窄（最多 BTN_W）
	const float n = static_cast<float>(list.size());
	const float bw = std::min(BTN_W, (W - 60 - (n - 1) * BTN_GAP) / n);
	const float total = n * bw + (n - 1) * BTN_GAP;
	for(size_t i = 0; i < list.size(); ++i) {
		list[i].x = (W - total) / 2 + i * (bw + BTN_GAP);
		list[i].y = y;
		list[i].w = bw;
		list[i].h = BTN_H;
	}
	return list;
}

bool DoodleHome::button_at(double mx, double my, Btn &id) const {
	// 回傳「有沒有點到」，點到的是哪一個放進 id。
	// 不回傳 Button 的指標：buttons() 每次都是新算的 vector，函式結束就不見了，指標會變成懸空指標
	for(const Button &b : buttons())
		if(b.enabled && mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h) { id = b.id; return true; }
	return false;
}

// ───────────────────────── v2：裝潢模式 ─────────────────────────

DoodleHome::Action DoodleHome::update_decorating(double mx, double my, bool ldown, bool lpress, bool rpress) {
	const Pet::Room r = room();
	if(pressed(ALLEGRO_KEY_ESCAPE) || pressed(ALLEGRO_KEY_TAB) || pressed(ALLEGRO_KEY_ENTER)) return press(Btn::DONE);
	Btn id;
	if(lpress && !pen.is_drawing() && button_at(mx, my, id)) return press(id);

	// 畫：只能在房間裡（牆的上緣到地板）下筆；畫到一半跑出去，點會被夾回房間裡
	const bool inside = mx >= r.left + 2 && mx <= r.right - 2 && my >= r.top + 2 && my <= r.floor;
	const bool down = ldown && (pen.is_drawing() || (lpress && inside));
	const Point pos(clamp(mx, r.left + 2, r.right - 2), clamp(my, r.top + 2, r.floor));
	// 家裡畫畫不花炭粉：付費函式永遠回傳 true（StrokeRecorder 本來就讓「錢從哪裡扣」由擁有它的人決定）
	if(pen.update(pos, down, pen_was_down, [](double) { return true; })) finish_stroke(pen.take());
	pen_was_down = down;

	// 擦：右鍵點家具
	if(rpress) {
		const int idx = furniture_at(mx, my);
		if(idx >= 0) erase(idx);
	}
	return Action::NONE;
}

void DoodleHome::finish_stroke(const std::vector<Point> &stroke) {
	double len = 0;
	for(size_t i = 1; i < stroke.size(); ++i) len += Point::dist(stroke[i - 1], stroke[i]);
	if(len < MIN_STROKE) return;   // 不小心點一下：不算
	if(static_cast<int>(furniture.size()) >= Furniture::MAX) {
		full_flash = FULL_FLASH;
		Sfx::play(Sfx::Id::UI_DENY);
		return;
	}
	furniture.push_back(Furniture::from_stroke(stroke, room()));
	const Furniture &f = furniture.back();
	// 畫好的「叮」：音高照種類（跟關卡一樣，聽得出變成什麼）＋ 冒一個字
	static const char *const NAMES[] = { "Shelf!", "Bouncy bed!", "Ball!", "Ladder!", "Wall art!" };
	static const float PITCH[] = { 1.0f, 1.25f, 1.12f, 0.85f, 0.75f };
	const int k = static_cast<int>(f.kind);
	Sfx::play(Sfx::Id::DRAWN_MADE, PITCH[k]);
	// 字冒在家具「實際的位置」上方：床會被放到地板上、架子會被拉直，跟下筆的地方不一定一樣
	double lx = 0, ly = 0;
	switch(f.kind) {
		case Furniture::Kind::SHELF:
		case Furniture::Kind::BED:    lx = (f.x0 + f.x1) / 2; ly = f.y - 16; break;
		case Furniture::Kind::BALL:   lx = f.bx; ly = f.by - f.r - 12; break;
		case Furniture::Kind::LADDER: lx = f.x0; ly = f.y - 12; break;
		case Furniture::Kind::ART:
			for(const Point &p : stroke) { lx += p.x; ly += p.y; }
			lx /= stroke.size(); ly = ly / stroke.size() - 20;
			break;
	}
	labels.push_back({ NAMES[k], lx, ly, LABEL_FRAMES });
	save_room();
}

void DoodleHome::erase(int idx) {
	if(idx < 0 || idx >= static_cast<int>(furniture.size())) return;
	// 橡皮擦屑：沿著那一筆撒一些，往下掉
	const std::vector<Point> &s = furniture[idx].stroke;
	for(size_t i = 0; i < s.size(); i += std::max<size_t>(1, s.size() / 12)) {
		std::uniform_real_distribution<double> v(-1.5, 1.5);
		const double px = furniture[idx].kind == Furniture::Kind::BALL ? furniture[idx].bx + (s[i].x - furniture[idx].ox) * 0.5 : s[i].x;
		const double py = furniture[idx].kind == Furniture::Kind::BALL ? furniture[idx].by + (s[i].y - furniture[idx].oy) * 0.5 : s[i].y;
		crumbs.push_back({ px, py, v(rng), v(rng) - 1.5, 30 + static_cast<int>(rng() % 20) });
	}
	Sfx::play(Sfx::Id::ERASED);
	if(press_ball == idx) press_ball = -1;
	else if(press_ball > idx) --press_ball;
	furniture.erase(furniture.begin() + idx);
	// 站在被擦掉的架子上的住戶，下一幀發現腳下沒東西，自己會掉下來（Pet::update 的檢查）
	save_room();
}

int DoodleHome::furniture_at(double mx, double my) const {
	// 球最上面，其次是梯子、架子、床，壁畫在牆上最底下：跟 draw 的順序相反
	static const Furniture::Kind ORDER[] = { Furniture::Kind::BALL, Furniture::Kind::LADDER, Furniture::Kind::SHELF,
	                                         Furniture::Kind::BED, Furniture::Kind::ART };
	for(Furniture::Kind k : ORDER)
		for(int i = static_cast<int>(furniture.size()) - 1; i >= 0; --i)
			if(furniture[i].kind == k && furniture[i].contains(mx, my)) return i;
	return -1;
}

int DoodleHome::ball_at(double mx, double my) const {
	for(int i = static_cast<int>(furniture.size()) - 1; i >= 0; --i)
		if(furniture[i].kind == Furniture::Kind::BALL && furniture[i].contains(mx, my)) return i;
	return -1;
}

void DoodleHome::load_room() {
	furniture.clear();
	std::ifstream in(ROOM_FILE);
	if(!in) return;   // 第一次玩：還沒有 room.txt，家裡空空的
	const Pet::Room r = room();
	std::string line;
	while(std::getline(in, line) && static_cast<int>(furniture.size()) < Furniture::MAX) {
		if(!line.empty() && line.back() == '\r') line.pop_back();   // Windows 換行
		if(line.rfind("F ", 0) != 0) continue;                      // 標頭（DOODLEROOM 1）或看不懂的行：跳過
		if(!Furniture::from_line(line, r, furniture))
			std::fprintf(stderr, "[room.txt] skipped a broken line\n");
	}
	for(Furniture &f : furniture) f.fit(r);   // 全螢幕時畫的、現在視窗比較窄：挪進房間
}

void DoodleHome::save_room() const {
	std::ofstream out(ROOM_FILE);
	if(!out) { std::fprintf(stderr, "[room.txt] cannot write\n"); return; }
	out << "DOODLEROOM 1\n";
	for(const Furniture &f : furniture) out << f.to_line() << "\n";
}

// ───────────────────────── v2：住戶之間、住戶跟球 ─────────────────────────

void DoodleHome::update_social(const Pet::Room &r) {
	const int n = static_cast<int>(pets.size());
	auto standing = [](const Pet &p) {   // 站在地上、可以被撞、可以踢球的狀態
		const Pet::State s = p.get_state();
		return s == Pet::State::IDLE || s == Pet::State::WALK || s == Pet::State::SLEEP || s == Pet::State::GREET || s == Pet::State::COME;
	};

	// 1. 被丟出去、飛很快的撞到站著的：對方嚇一跳被撞開，自己往回彈
	for(int i = 0; i < n; ++i) {
		if(!pets[i].is_flying_fast()) continue;
		for(int j = 0; j < n; ++j) {
			if(i == j || !standing(pets[j])) continue;
			const Pet &a = pets[i], &b = pets[j];
			// 兩個身體的框有沒有重疊（左右縮一點，擦過去不算）。上下直接比框：一高一矮的也撞得到
			if(std::fabs(a.get_x() - b.get_x()) < (a.get_w() + b.get_w()) * 0.4 && a.top() < b.get_y() && a.get_y() > b.top()) {
				const double dir = sign(b.get_x() - a.get_x());
				pets[j].knock(dir);
				pets[i].bounce_off(-dir);
				break;
			}
		}
	}

	// 2. 打招呼：兩隻都有空、站在同一個高度、身體邊緣靠得夠近
	for(int i = 0; i < n; ++i)
		for(int j = i + 1; j < n; ++j) {
			Pet &a = pets[i], &b = pets[j];
			if(!a.can_greet() || !b.can_greet() || std::fabs(a.get_y() - b.get_y()) > 1) continue;
			if(std::fabs(a.get_x() - b.get_x()) < (a.get_w() + b.get_w()) / 2 + GREET_RANGE) {
				a.greet(b.get_x());
				b.greet(a.get_x());
			}
		}

	// 3. 擠在一起睡：想睡的時候，如果地板上已經有人在睡，就走到牠旁邊、面向牠睡
	for(int i = 0; i < n; ++i) {
		if(!pets[i].is_sleepy() || !pets[i].on_floor(r)) continue;
		int sleeper = -1;
		for(int j = 0; j < n; ++j)
			if(j != i && pets[j].get_state() == Pet::State::SLEEP && pets[j].on_floor(r)) { sleeper = j; break; }
		if(sleeper < 0) continue;
		const Pet &s = pets[sleeper];
		const double gap = (s.get_w() + pets[i].get_w()) / 2 + 2;
		const double side = sign(pets[i].get_x() - s.get_x());   // 從哪邊來就睡哪邊
		double tx = s.get_x() + side * gap;
		if(tx - pets[i].get_w() / 2 < r.left || tx + pets[i].get_w() / 2 > r.right) tx = s.get_x() - side * gap;   // 那邊是牆：睡另一邊
		pets[i].sleep_beside(clamp(tx, r.left + pets[i].get_w() / 2, r.right - pets[i].get_w() / 2), side > 0);
	}

	// 4. 球：碰到想踢球的、或球滾過去碰到有空的 → 踢。睡著的被球打到會嚇醒
	int k = -1;
	for(Furniture &ball : furniture) {
		if(ball.kind != Furniture::Kind::BALL) continue;
		++k;
		if(ball.speed() < 0.1) ball.rally = 0;          // 停下來了：這一輪傳球結束
		if(ball.is_held() || ball.kick_cd > 0) continue;
		for(int i = 0; i < n; ++i) {
			Pet &p = pets[i];
			if(!standing(p)) continue;
			const bool touch = std::fabs(ball.bx - p.get_x()) < p.get_w() / 2 + ball.r - 2
			                && ball.by + ball.r > p.top() && ball.by - ball.r < p.get_y();
			if(!touch) continue;
			if(p.get_state() == Pet::State::SLEEP) {
				if(ball.speed() > 3) { ball.vx = -ball.vx * 0.5; ball.kick_cd = 15; p.knock(sign(p.get_x() - ball.bx) * 0.5); }
				continue;
			}
			if(p.wants_ball(k) || ball.speed() > 1.5) {
				kick_ball(ball, k, p, r);
				break;
			}
		}
	}
}

void DoodleHome::kick_ball(Furniture &ball, int ball_idx, Pet &kicker, const Pet::Room &r) {
	std::uniform_real_distribution<double> u(0, 1);
	// 傳球：找一隻有空、站在地上、離得不會太近的隊友，往牠那邊踢，牠就會跑來接
	int mate = -1;
	double best = 1e9;
	if(ball.rally < RALLY_MAX) {
		for(size_t j = 0; j < pets.size(); ++j) {
			const Pet &q = pets[j];
			if(&q == &kicker || !q.on_floor(r) || !(q.get_state() == Pet::State::IDLE || q.get_state() == Pet::State::WALK)) continue;
			const double d = std::fabs(q.get_x() - ball.bx);
			if(d > 60 && d < best) { best = d; mate = static_cast<int>(j); }
		}
	}
	if(mate >= 0) {
		const double dx = pets[mate].get_x() - ball.bx;
		// 滾的距離大約跟初速成正比：遠的踢大力一點（有上下限）
		ball.kick(sign(dx) * clamp(std::fabs(dx) / 45, 3, 7), -3.5);
		++ball.rally;
		if(u(rng) < 0.7) pets[mate].chase_ball(ball_idx);
	} else {
		// 沒有隊友：往前（從住戶往球的方向）隨便踢
		const double dir = sign(ball.bx - kicker.get_x());
		ball.kick(dir * (3 + 3 * u(rng)), -(3 + 4 * u(rng)));
		ball.rally = 0;
	}
	kicker.kicked();
}

// ───────────────────────── 畫 ─────────────────────────

void DoodleHome::draw() const {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float W = DC->window_width, H = DC->window_height;
	const Pet::Room r = room();
	const float floor = r.floor;

	// 1. 牆：紙 + 筆記本的淡藍橫線
	al_draw_filled_rectangle(0, 0, W, H, paper());
	for(float y = 110; y < floor; y += 32)
		al_draw_line(0, y, W, y, al_map_rgb(205, 222, 240), 1);
	// 地板：木頭色 + 斜線紋
	al_draw_filled_rectangle(0, floor, W, H, al_map_rgb(236, 224, 200));
	for(float x = -40; x < W; x += 26)
		al_draw_line(x, H, x + 40, floor, al_map_rgb(214, 198, 168), 1.5f);
	Sketch::line(0, floor, W, floor);
	Sketch::line(r.left, 104, r.left, floor);
	Sketch::line(r.right, 104, r.right, floor);

	// 2. 左牆上的窗戶
	const float wx = r.left + 40, wy = 140;
	al_draw_filled_rectangle(wx, wy, wx + 120, wy + 90, al_map_rgb(214, 234, 248));
	Sketch::rect(wx, wy, 120, 90);
	Sketch::line(wx + 60, wy, wx + 60, wy + 90);
	Sketch::line(wx, wy + 45, wx + 120, wy + 45);

	// 3. 右邊的門：開著的時候看得到裡面暗暗的；門板往外轉開，越開越窄（假的透視）
	const float dx0 = r.door_x - DOOR_HALF_W, dx1 = r.door_x + DOOR_HALF_W, dtop = floor - DOOR_H;
	al_draw_filled_rectangle(dx0, dtop, dx1, floor, al_map_rgb(95, 85, 75));
	const float k = static_cast<float>(door_open) / DOOR_FRAMES;   // 0 = 關、1 = 全開
	const float panel_w = (dx1 - dx0) * (1 - 0.8f * k);
	al_draw_filled_rectangle(dx1 - panel_w, dtop, dx1, floor, al_map_rgb(205, 165, 115));
	Sketch::rect(dx1 - panel_w, dtop, panel_w, floor - dtop);
	al_draw_filled_circle(dx1 - panel_w + 9, floor - DOOR_H / 2, 3.5f, pencil());   // 門把
	Sketch::rect(dx0 - 4, dtop - 4, dx1 - dx0 + 8, floor - dtop + 4);              // 門框

	// 3b. 家具：牆上的壁畫最底下，然後梯子、架子、床、球，住戶最後畫（站在家具前面）
	static const Furniture::Kind ORDER[] = { Furniture::Kind::ART, Furniture::Kind::LADDER, Furniture::Kind::SHELF,
	                                         Furniture::Kind::BED, Furniture::Kind::BALL };
	for(Furniture::Kind k : ORDER)
		for(const Furniture &f : furniture)
			if(f.kind == k) f.draw(frame);
	for(const Crumb &c : crumbs)
		al_draw_filled_circle(c.x, c.y, 2.2f, al_map_rgba_f(0.55f * c.life / 50, 0.5f * c.life / 50, 0.5f * c.life / 50, std::min(1.0f, c.life / 50.0f)));

	// 4. 住戶：地上的先畫，空中／被抓著的最後畫（才會在別人前面）
	for(int pass = 0; pass < 2; ++pass)
		for(size_t i = 0; i < pets.size(); ++i) {
			const Pet::State s = pets[i].get_state();
			const bool flying = (s == Pet::State::AIR || s == Pet::State::HELD);
			if(flying == (pass == 1)) pets[i].draw(static_cast<int>(i) == selected);
		}
	if(newcomer) newcomer->draw(false);

	// 4b. 裝潢模式：正在畫的那一筆、畫完冒出來的字
	if(decorating && pen.current().size() >= 2) Doodle::draw_strokes({ pen.current() }, 0, 0, Sketch::seed());
	for(const Label &l : labels) {
		const float a = std::min(1.0f, l.timer / 20.0f);
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgba_f(0.16f * a, 0.16f * a, 0.16f * a, a), l.x, l.y - 20, ALLEGRO_ALIGN_CENTRE, l.text.c_str());
	}

	// 5. 標題、說明
	Sketch::text(FC->caviar_dreams[FontSize::LARGE], pencil(), W / 2, 16, ALLEGRO_ALIGN_CENTRE, "Doodle Home");
	char sub[96];
	if(decorating)                 std::snprintf(sub, sizeof(sub), "Decorating!  furniture %d / %d", static_cast<int>(furniture.size()), Furniture::MAX);
	else if(mode == Mode::PICK)    std::snprintf(sub, sizeof(sub), "Who comes along?");
	else if(mode == Mode::MOVE_IN) std::snprintf(sub, sizeof(sub), "Home is full! Release one so the new doodle can move in");
	else                           std::snprintf(sub, sizeof(sub), "Residents %d / %d", static_cast<int>(pets.size()), SaveBook::SLOTS);
	Text::draw(FC->courier_new[FontSize::MEDIUM], al_map_rgb(90, 90, 90), W / 2, 70, ALLEGRO_ALIGN_CENTRE, sub);

	if(pets.empty() && !newcomer)
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], gray(), (r.left + r.door_x) / 2, floor - 120, ALLEGRO_ALIGN_CENTRE,
			"Nobody lives here yet - draw a doodle!");

	// 地板上：裝潢模式的畫法說明；選中的那隻是什麼體型；沒選的話提示怎麼玩
	if(decorating) {
		const char *tip = full_flash > 0 ? "Your home is full of furniture! Right click something to erase it."
		                                 : "line: shelf   zigzag: bed   circle: ball   vertical: ladder   other: wall art";
		Text::draw(FC->courier_new[FontSize::SMALL], full_flash > 0 ? al_map_rgb(170, 40, 40) : al_map_rgb(110, 100, 85),
			W / 2, floor + 10, ALLEGRO_ALIGN_CENTRE, tip);
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(110, 100, 85), W / 2, floor + 36, ALLEGRO_ALIGN_CENTRE,
			"right click: erase    Tab / Esc: done");
	} else if(selected >= 0 && selected < static_cast<int>(pets.size())) {
		const DoodleTraits &t = ShapeClassifier::traits_of(pets[selected].get_type());
		char info[96];
		std::snprintf(info, sizeof(info), "%s  -  %s", t.name, t.desc);
		Text::draw(FC->courier_new[FontSize::MEDIUM], pencil(), W / 2, floor + 18, ALLEGRO_ALIGN_CENTRE, info);
	} else if(!pets.empty()) {
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(110, 100, 85), W / 2, floor + 22, ALLEGRO_ALIGN_CENTRE,
			mode == Mode::BROWSE ? "click: jump   drag: throw   right click: call   Tab: decorate"
			                     : "click: jump    drag: throw    right click: call everyone");
	}

	// 6. 按鈕（確認框開著的時候，底下的按鈕不畫，免得以為還能按）
	if(confirming) {
		al_draw_filled_rectangle(0, 0, W, H, al_map_rgba(0, 0, 0, 140));
		al_draw_filled_rounded_rectangle(W / 2 - 250, H / 2 - 100, W / 2 + 250, H / 2 + 90, 10, 10, paper());
		al_draw_rounded_rectangle(W / 2 - 250, H / 2 - 100, W / 2 + 250, H / 2 + 90, 10, 10, pencil(), 2);
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], pencil(), W / 2, H / 2 - 82, ALLEGRO_ALIGN_CENTRE, "Release this doodle?");
		Text::draw(FC->courier_new[FontSize::MEDIUM], al_map_rgb(150, 40, 40), W / 2, H / 2 - 36, ALLEGRO_ALIGN_CENTRE,
			"It will leave your home forever.");
	}
	const double mx = DC->mouse.x, my = DC->mouse.y;
	for(const Button &b : buttons()) {
		const bool hover = b.enabled && mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h;
		al_draw_filled_rounded_rectangle(b.x, b.y, b.x + b.w, b.y + b.h, 8, 8, paper());
		al_draw_rounded_rectangle(b.x, b.y, b.x + b.w, b.y + b.h, 8, 8, hover ? RedPen::color() : pencil(), hover ? 3 : 2);
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], b.enabled ? pencil() : al_map_rgb(185, 185, 185),
			b.x + b.w / 2, b.y + 6, ALLEGRO_ALIGN_CENTRE, b.label);
	}
}
