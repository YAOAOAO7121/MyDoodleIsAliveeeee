#include "DoodleCanvas.h"
#include "../render/Render.h"
#include "../Utils.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "Sketch.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>

namespace {
	constexpr double INK_MAX = 2500.0;        // 炭粉上限（總線長）
	constexpr double TARGET_SIZE = 90.0;      // 進遊戲後，角色最長的一邊統一縮放成幾 px

	// 調色盤：右上角一排圓點
	constexpr float PAL_Y = 32, PAL_GAP = 46, PAL_R = 15;
	// 調色盤靠右上角：從畫面右邊往左 280 px 開始排（全螢幕時畫面比較寬，跟著右邊走）
	float pal_x() { return DataCenter::get_instance()->window_width - 280.0f; }
	float swatch_x(int i) { return pal_x() + i * PAL_GAP; }
	bool in_palette(const Point &m) {
		return m.x > pal_x() - PAL_R - 6 && m.x < swatch_x(Paint::COUNT - 1) + PAL_R + 6 &&
		       m.y > PAL_Y - PAL_R - 6 && m.y < PAL_Y + PAL_R + 6;
	}
}

void DoodleCanvas::update() {
	DataCenter *DC = DataCenter::get_instance();

	// R：清空重畫。邊緣偵測，否則按住 R 會每幀都清一次
	if(DC->key_state[ALLEGRO_KEY_R] && !DC->prev_key_state[ALLEGRO_KEY_R]) {
		if(!is_empty()) Sfx::play(Sfx::Id::ERASED);   // 整張擦掉：「噗」（本來就空的就不用響）
		reset();
		return;   // 這一幀只做清除，不處理滑鼠
	}

	update_palette();
	// 在調色盤上按下去是「選顏色」，不是起筆：這一幀不交給 recorder。
	// 之後按著不放也不會起筆，因為 recorder 只在「剛按下」的那一幀開始一筆
	if(!recorder.is_drawing() && in_palette(DC->mouse)) return;

	// 記錄一筆的規則交給 recorder；畫布只決定兩件事：用螢幕座標、從畫布自己的炭粉扣
	auto pay = [this](double amount) { return spend_ink(amount); };
	if(recorder.update(DC->mouse, DC->mouse_state[1], DC->prev_mouse_state[1], pay)) {
		strokes.push_back(recorder.take());   // 畫完一筆，收進已完成的筆畫
		colors.push_back(paint);              // 記住這一筆是用哪一號顏料畫的
	}
}

void DoodleCanvas::update_palette() {
	DataCenter *DC = DataCenter::get_instance();
	const int before = paint;
	// 數字鍵 1～6：1 = 鉛筆，2～6 = 顏料（還沒解鎖的按了沒反應）
	for(int i = 0; i < Paint::COUNT; ++i)
		if(DC->key_state[ALLEGRO_KEY_1 + i] && !DC->prev_key_state[ALLEGRO_KEY_1 + i] && Paint::is_unlocked(i))
			paint = i;
	// 點調色盤
	if(DC->mouse_state[1] && !DC->prev_mouse_state[1]) {
		for(int i = 0; i < Paint::COUNT; ++i) {
			const double dx = DC->mouse.x - swatch_x(i), dy = DC->mouse.y - PAL_Y;
			if(dx * dx + dy * dy <= (PAL_R + 4) * (PAL_R + 4) && Paint::is_unlocked(i)) paint = i;
		}
	}
	if(!Paint::is_unlocked(paint)) paint = Paint::PENCIL;   // 換了一份存檔、解鎖變少時的保險
	if(paint != before) Sfx::play(Sfx::Id::UI_MOVE);
}

void DoodleCanvas::reset() {
	strokes.clear();
	colors.clear();
	ink_used = 0;
	recorder.cancel();
}

bool DoodleCanvas::spend_ink(double amount) {
	if(ink_used + amount > INK_MAX)   // 先檢查……
		return false;
	ink_used += amount;               // ……再修改
	return true;
}

std::unique_ptr<Doodle> DoodleCanvas::create_doodle() const {
	GAME_ASSERT(!is_empty(), "create_doodle() called on an empty canvas.");

	// 1. 找外框：掃過所有點，記下最小和最大的 x、y
	double min_x = strokes[0][0].x, max_x = min_x;
	double min_y = strokes[0][0].y, max_y = min_y;
	for(const std::vector<Point> &s : strokes) {
		for(const Point &p : s) {
			min_x = std::min(min_x, p.x);  max_x = std::max(max_x, p.x);
			min_y = std::min(min_y, p.y);  max_y = std::max(max_y, p.y);
		}
	}

	// 2. 統一大小：把「比較長的那一邊」縮放成 TARGET_SIZE，長寬比例不變
	//    不管在畫布上畫得多大多小，進遊戲後都差不多大；高瘦的還是高瘦、矮胖的還是矮胖
	const double raw_w = max_x - min_x;
	const double raw_h = max_y - min_y;
	const double longest = std::max(raw_w, raw_h);
	const double scale = (longest < 1) ? 1.0 : TARGET_SIZE / longest;   // 只點一下時長度是 0，不能除

	// 邊距：點是線的「中心」，粗線有一半凸在外面，加上抖動還會再偏移，不留邊距會被切掉
	const double pad = Doodle::PAD;
	const int w = static_cast<int>(std::ceil(raw_w * scale + 2 * pad));
	const int h = static_cast<int>(std::ceil(raw_h * scale + 2 * pad));

	// 3. 轉成 local 座標並縮放：先平移讓外框左上角變 (0, 0)，再縮放，最後留出邊距
	//    只縮放「點的位置」，線的粗細不變，所以每隻角色的筆觸粗細都一致
	Strokes local = strokes;
	for(std::vector<Point> &s : local) {
		for(Point &p : s) {
			p.x = (p.x - min_x) * scale + pad;
			p.y = (p.y - min_y) * scale + pad;
		}
	}

	// 4. 建立成品，Doodle 的建構子會負責烘焙
	return std::make_unique<Doodle>(local, w, h, colors);
}

void DoodleCanvas::draw() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	ALLEGRO_COLOR ink = al_map_rgb(40, 40, 40);

	// 筆畫：跟烘焙時呼叫同一個函式，保證「畫的時候」和「成品」長得一樣；畫的時候就已經在抖動
	Doodle::draw_strokes(strokes, 0, 0, Sketch::seed(), colors);
	if(recorder.is_drawing())                            // 正在畫的那一筆也要畫出來（用現在選的顏料）
		Doodle::draw_strokes({ recorder.current() }, 0, 0, Sketch::seed(), { paint });
	draw_palette();

	// 炭粉條：鉛筆框 + 斜線陰影表示剩下多少
	const float bx = 20, by = 20, bw = 200, bh = 16;
	const float ratio = 1.0f - ink_used / INK_MAX;
	Sketch::hatch(bx, by, bw * ratio, bh);
	Sketch::rect(bx, by, bw, bh);

	// 操作提示（模板字型不支援中文，先用英文）
	Sketch::text(FC->courier_new[FontSize::MEDIUM], ink,
		DC->window_width / 2.0, DC->window_height - 40,
		ALLEGRO_ALIGN_CENTRE, "R: redraw   ENTER: confirm   B: saved doodles");
}

void DoodleCanvas::draw_palette() {
	FontCenter *FC = FontCenter::get_instance();
	for(int i = 0; i < Paint::COUNT; ++i) {
		const float x = swatch_x(i);
		if(Paint::is_unlocked(i)) {
			al_draw_filled_circle(x, PAL_Y, PAL_R, Paint::color(i));
			Sketch::circle(x, PAL_Y, PAL_R);
			if(i == paint) Sketch::circle(x, PAL_Y, PAL_R + 6);   // 選中的：外面多畫一圈
		} else {
			// 還沒解鎖：空心圈 + 問號
			Sketch::circle(x, PAL_Y, PAL_R);
			Text::draw(FC->courier_new[FontSize::MEDIUM], al_map_rgb(150, 150, 150), x, PAL_Y - 11, ALLEGRO_ALIGN_CENTRE, "?");
		}
	}
	Text::drawf(FC->courier_new[FontSize::SMALL], al_map_rgb(90, 90, 90), pal_x() - PAL_R, PAL_Y + PAL_R + 10, 0,
	              "1-6: %s", Paint::name(paint));
}