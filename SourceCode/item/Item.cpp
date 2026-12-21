#include "Item.h"
#include "../data/DataCenter.h"
#include "../doodle/Sketch.h"
#include "../shapes/Rectangle.h"
#include "../audio/Sfx.h"
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr double POP_VY    = -6.0;   // 掉出來時先往上彈一下，玩家才看得到「有東西掉出來」
	constexpr double GRAVITY   = 0.4;
	constexpr double MAX_FALL  = 10.0;   // 最快掉多快：太快的話一幀就穿過薄平台
	constexpr int    LIFE      = 600;    // 10 秒後消失，地上才不會堆滿道具
	constexpr int    BLINK     = 120;    // 最後 2 秒開始閃，提醒玩家快消失了

	// 掉落機率（百分比）
	constexpr int DROP_CHANCE    = 30;   // 敵人死掉時有 30% 會掉東西
	constexpr int CHARCOAL_SHARE = 50;   // 掉的話：炭粉罐 50%、立可白 35%、炸彈 15%
	constexpr int WHITEOUT_SHARE = 35;

	// 效果
	constexpr double CHARCOAL_AMOUNT = 50;   // 炭粉罐補多少炭粉（上限 100）
	constexpr int    WHITEOUT_HEAL   = 2;    // 立可白補幾滴血
}

Item::Item(ItemType type, double cx, double cy)
	: type(type), x(cx - SIZE / 2), y(cy - SIZE / 2), vy(POP_VY), life(LIFE) {
	shape = std::make_unique<Rectangle>(x, y, x + SIZE, y + SIZE);
}

std::unique_ptr<Item> Item::floating(ItemType type, double cx, double cy) {
	// 先用一般的建構子做出來，再改成「浮空」：不用為了一個旗標再多寫一個建構子
	auto it = std::make_unique<Item>(type, cx, cy);
	it->floats = true;
	it->landed = true;   // 當作已經「停好了」：不受重力，而且會上下浮動
	it->vy = 0;
	return it;
}

std::optional<ItemType> Item::roll_drop(std::mt19937 &rng) {
	std::uniform_int_distribution<int> d100(0, 99);   // 0 ~ 99，剛好 100 種結果 = 百分比
	if(d100(rng) >= DROP_CHANCE) return std::nullopt;
	// 第二次擲骰決定種類：0~49 炭粉罐、50~84 立可白、85~99 炸彈
	const int r = d100(rng);
	if(r < CHARCOAL_SHARE) return ItemType::CHARCOAL;
	if(r < CHARCOAL_SHARE + WHITEOUT_SHARE) return ItemType::WHITEOUT;
	return ItemType::BOMB;
}

void Item::update() {
	DataCenter *DC = DataCenter::get_instance();
	++frame;
	if(floats) {
		// 浮空道具：不掉、不消失；被吃掉的話倒數，時間到長回來（「啵」一聲）
		if(regrow > 0 && --regrow == 0) Sfx::play_at(Sfx::Id::PICK_CHARCOAL, x + SIZE / 2, 1.6f);
		return;
	}
	if(!landed) {
		vy = std::min(vy + GRAVITY, MAX_FALL);
		const double prev_bottom = y + SIZE;
		y += vy;
		// 落地判斷跟 DrawnBall 一樣：往下掉、而且這一幀「底部穿過」某塊地形的上緣，才算踩到。
		// 只看「現在有沒有重疊」的話，從方塊旁邊掉下去也會被誤判成站在上面
		if(vy > 0) {
			const double cx = x + SIZE / 2;
			for(auto &t : DC->terrain) {
				if(t->is_removed() || !t->is_floor()) continue;   // 禁畫區、開關不是地板
				if(cx < t->get_left() || cx > t->get_right()) continue;
				if(prev_bottom <= t->get_top() + 0.5 && y + SIZE >= t->get_top()) {
					y = t->get_top() - SIZE;
					vy = 0;
					landed = true;
					break;
				}
			}
		}
		if(y > DC->world_h) alive = false;   // 掉進坑裡就沒了
	}
	shape->update_center_x(x + SIZE / 2);
	shape->update_center_y(y + SIZE / 2);
	if(--life <= 0) alive = false;
}

void Item::apply() {
	if(!alive) return;
	DataCenter *DC = DataCenter::get_instance();
	switch(type) {
		case ItemType::CHARCOAL:
			Sfx::play(Sfx::Id::PICK_CHARCOAL);
			DC->player->refill_charcoal(CHARCOAL_AMOUNT);
			break;
		case ItemType::WHITEOUT:
			Sfx::play(Sfx::Id::PICK_WHITEOUT);
			DC->player->heal(WHITEOUT_HEAL);
			break;
		case ItemType::BOMB: {
			Sfx::play(Sfx::Id::BOMB);
			// 只擦「畫面上看得到的」敵人：玩家看不到的地方突然少了怪，反而會覺得奇怪
			const double l = DC->camera_x, t = DC->camera_y;
			const double r = l + DC->view_w(), b = t + DC->view_h();
			for(auto &e : DC->enemies) {
				const double ex = e->shape->center_x(), ey = e->shape->center_y();
				if(e->is_alive() && ex > l && ex < r && ey > t && ey < b)
					e->on_bomb();   // 多型：小怪直接被擦掉，之後的 Boss 會覆寫成「只扣一段血」
			}
			break;
		}
	}
	if(floats) regrow = REGROW;   // 浮空道具：先消失，過一陣子再長回來
	else       alive = false;
}

void Item::draw() {
	if(floats && regrow > 0) {
		// 長回來中：一個虛線的圈，越長越大，玩家知道「等一下這裡會再出現」
		const float k = 1.0f - static_cast<float>(regrow) / REGROW;
		const float cx = static_cast<float>(x + SIZE / 2), cy = static_cast<float>(y + SIZE / 2);
		const float r = 4 + 12 * k, a = 0.25f + 0.35f * k;
		for(int i = 0; i < 8; ++i)
			al_draw_arc(cx, cy, r, i * 0.785f, 0.4f, al_map_rgba_f(0.3f * a, 0.3f * a, 0.3f * a, a), 2);
		return;
	}
	// 最後 2 秒：每 8 幀閃一次（這 4 幀不畫）
	if(!floats && life < BLINK && (life / 4) % 2 == 0) return;
	if(floats) {
		// 浮空：上面一條細線吊著（像用膠帶黏在紙上），周圍一圈淡淡的光
		const float cx = static_cast<float>(x + SIZE / 2);
		const float bob = static_cast<float>(std::sin(frame * 0.08) * 3);
		al_draw_line(cx, static_cast<float>(y) - 22 + bob, cx, static_cast<float>(y) - 4 + bob, al_map_rgb(150, 150, 150), 1.5f);
		al_draw_filled_circle(cx, static_cast<float>(y + SIZE / 2) + bob, 20, al_map_rgba_f(0.12f, 0.12f, 0.1f, 0.12f));
	}
	// 落地後上下浮動 3 px，看起來「可以撿」；碰撞框不跟著動，判斷才穩定
	const float bob = landed ? static_cast<float>(std::sin(frame * 0.08) * 3) : 0.0f;
	const float cx = static_cast<float>(x + SIZE / 2);
	const float bottom = static_cast<float>(y + SIZE) + bob;

	switch(type) {
		case ItemType::CHARCOAL: {
			// 炭粉罐：塗黑的罐身 + 蓋子
			const float w = 20, h = 20;
			Sketch::hatch(cx - w / 2, bottom - h, w, h);
			Sketch::rect(cx - w / 2, bottom - h, w, h);
			Sketch::rect(cx - w / 2 - 2, bottom - h - 6, w + 4, 6);
			break;
		}
		case ItemType::WHITEOUT: {
			// 立可白：白色筆身（實心白色，蓋住後面的考卷題目）+ 斜線塗黑的筆蓋 + 筆尖
			const float w = 12, h = 22;
			al_draw_filled_rectangle(cx - w / 2, bottom - h, cx + w / 2, bottom, al_map_rgb(255, 255, 255));
			Sketch::rect(cx - w / 2, bottom - h, w, h);
			Sketch::hatch(cx - w / 2, bottom - h, w, 8);
			Sketch::line(cx - 3, bottom - h, cx, bottom - h - 5);
			Sketch::line(cx, bottom - h - 5, cx + 3, bottom - h);
			break;
		}
		case ItemType::BOMB: {
			// 橡皮擦炸彈：粉紅橡皮擦（跟換裝站同一個顏色）+ 引線 + 會閃的火花
			const float w = 26, h = 14;
			al_draw_filled_rounded_rectangle(cx - w / 2, bottom - h, cx + w / 2, bottom, 4, 4, al_map_rgb(244, 160, 172));
			Sketch::rect(cx - w / 2, bottom - h, w, h);
			Sketch::line(cx, bottom - h, cx + 4, bottom - h - 6);
			Sketch::line(cx + 4, bottom - h - 6, cx + 2, bottom - h - 11);
			if((frame / 5) % 2 == 0)
				al_draw_filled_circle(cx + 2, bottom - h - 12, 3, al_map_rgb(240, 150, 40));
			break;
		}
	}
}
