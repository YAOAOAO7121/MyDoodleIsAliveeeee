#include "EraserMonster.h"
#include "../data/DataCenter.h"
#include "../data/ImageCenter.h"
#include "../drawn/DrawnObject.h"
#include "../level/Level.h"
#include "../shapes/Rectangle.h"
#include "../doodle/Sketch.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr char BODY_PATH[]  = "./assets/image/enemy/eraser.png";
	constexpr char CRUMB_PATH[] = "./assets/image/enemy/eraser_crumb.png";

	constexpr int    HP             = 4;
	constexpr int    CONTACT_DAMAGE = 1;
	constexpr double SPEED          = 1.2;   // 巡邏速度：比塗鴉蟲慢，平常看起來懶懶的
	constexpr double CHARGE_SPEED   = 3.5;   // 看到畫的東西就衝
	constexpr double SIGHT          = 200;   // 往前看多遠
	constexpr int    ERASE_FRAMES   = 40;    // 要搓 40 幀（約 0.67 秒）才擦得掉：留時間給玩家反應
	constexpr int    CRUMB_INTERVAL = 5;     // 搓的時候每 5 幀掉一粒屑
	constexpr int    CRUMB_BURST    = 6;     // 擦掉那一刻再噴一把
	constexpr int    CRUMB_LIFE     = 60;    // 屑留在畫面上 1 秒
	constexpr double CRUMB_GRAVITY  = 0.3;
	constexpr int    BOIL_INTERVAL  = 8;     // 跟塗鴉蟲同一個抖動節奏
	constexpr double REACH          = 12;    // 手可以伸多長：站在坑邊也擦得到「從坑裡畫出來」的平台
}

EraserMonster::EraserMonster(double x, double left, double right, double from_y)
	: Enemy(x, 0, 0, 0, HP, CONTACT_DAMAGE), left(left), right(right) {
	ImageCenter *IC = ImageCenter::get_instance();
	body      = IC->get(BODY_PATH);
	crumb_img = IC->get(CRUMB_PATH);
	// 跟塗鴉蟲一樣：大小由圖片決定，底部踩在地面上
	w = al_get_bitmap_width(body);
	h = al_get_bitmap_height(body);
	stand_on_terrain(from_y);
}

DrawnObject *EraserMonster::find_drawn(const Shape &area) const {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &d : DC->drawn)
		if(d->is_alive() && area.overlap(*d->shape))
			return d.get();
	return nullptr;
}

void EraserMonster::update() {
	++frame;
	tick_flash();
	update_crumbs();
	if(update_airborne()) { state = State::PATROL; erase_timer = 0; return; }   // 在空中：搓到一半也中斷

	// 兩個偵測框，都跟自己一樣高：太高的平台擦不到（這是給玩家的生路）
	// 1. 身體：已經貼在畫出物件上 → 擦
	// 2. 視線：前方 SIGHT 寬 → 衝
	const Rectangle me(x - (dir < 0 ? REACH : 0), y, x + w + (dir > 0 ? REACH : 0), y + h);
	const double sight_left = (dir > 0) ? x + w : x - SIGHT;
	const Rectangle sight(sight_left, y, sight_left + SIGHT, y + h);

	// 為什麼每幀重新找，不把目標指標存起來？
	// 因為畫出的物件隨時可能消失（滿 5 個刪最舊、球的時間到、被別隻橡皮擦擦掉），
	// 存著的指標會變成「懸空指標」。這裡拿到的 touching 只在這一幀用，用完就丟，最安全。
	DrawnObject *touching = find_drawn(me);
	if(touching)                state = State::ERASE;
	else if(find_drawn(sight))  state = State::CHARGE;
	else                        state = State::PATROL;

	if(state != State::ERASE) erase_timer = 0;   // 被打斷（例如球彈走了）就要重搓

	switch(state) {
		case State::PATROL: {
			const double nx = x + dir * SPEED;
			if(can_step_to(nx, dir)) x = nx;
			else                     dir = -dir;   // 坑邊、平台邊緣、地形牆：回頭
			// 只轉向、不把 x 拉回邊界：衝出巡邏範圍擦完東西後，要自己走回來，不能瞬間移動
			if(x < left)            dir = 1;
			else if(x + w > right)  dir = -1;
			break;
		}
		case State::CHARGE: {
			// 衝到坑邊就停下來，不會為了擦東西跳進坑裡——就守在那邊等
			const double nx = x + dir * CHARGE_SPEED;
			if(can_step_to(nx, dir)) x = nx;
			break;
		}
		case State::ERASE:
			++erase_timer;
			if(erase_timer % CRUMB_INTERVAL == 0) {
				spawn_crumbs(1);
				Sfx::play_at(Sfx::Id::ERASER_RUB, x + w / 2);   // 跟掉屑同一個節奏：搓一下、響一下
			}
			if(erase_timer >= ERASE_FRAMES) {
				touching->kill();   // 只標記死亡，真正移除交給 OperationCenter::_remove_dead
				spawn_crumbs(CRUMB_BURST);
				Sfx::play_at(Sfx::Id::ERASED, x + w / 2);
				erase_timer = 0;
			}
			break;
	}

	x = std::max(0.0, std::min(x, DataCenter::get_instance()->world_w - w));   // 不要衝出世界
	sync_hitbox();
}

void EraserMonster::spawn_crumbs(int n) {
	// 從「正在擦的那一側」的底部噴出來
	const double front_x = (dir > 0) ? x + w : x;
	for(int i = 0; i < n; ++i) {
		// 用 Sketch::noise 當亂數：同一個 key 永遠得到同一個值（-1 ~ 1），不用另外管亂數種子
		const unsigned key = frame * 16 + i;
		Crumb c;
		c.x = front_x;
		c.y = y + h - 8;
		c.vx = Sketch::noise(key, 1) * 2.0;
		c.vy = -2.5 - std::fabs(Sketch::noise(key, 2)) * 2.0;   // 一定往上噴
		c.angle = Sketch::noise(key, 3) * 3.14f;
		c.spin = Sketch::noise(key, 4) * 0.3f;
		c.life = CRUMB_LIFE;
		crumbs.push_back(c);
	}
}

void EraserMonster::update_crumbs() {
	const double floor = y + h;   // 屑掉到橡皮擦腳底的高度就停（它可能站在平台上，不一定是地面）
	for(Crumb &c : crumbs) {
		c.vy += CRUMB_GRAVITY;
		c.x += c.vx;
		c.y += c.vy;
		c.angle += c.spin;
		if(c.y > floor) {   // 落地：停住、不再轉
			c.y = floor;
			c.vx = c.vy = 0;
			c.spin = 0;
		}
		--c.life;
	}
	// 跟 OperationCenter 一樣用 erase-remove 刪掉壽命到的
	crumbs.erase(std::remove_if(crumbs.begin(), crumbs.end(),
		[](const Crumb &c) { return c.life <= 0; }), crumbs.end());
}

void EraserMonster::draw() {
	const int boil = (frame / BOIL_INTERVAL) % 2;
	float angle = (boil ? 0.04f : -0.04f) + air_angle();   // 平常：跟塗鴉蟲一樣的 line boil；在空中會翻滾
	double ox = 0;                          // 只影響畫的位置，不影響碰撞框

	if(state == State::CHARGE) {
		angle += dir * 0.18f;               // 衝刺：身體往前傾
	} else if(state == State::ERASE) {
		ox = std::sin(erase_timer * 0.9) * 4;       // 搓：左右快速來回
		angle += std::sin(erase_timer * 0.9) * 0.08f;
	}

	const int flags = (dir < 0) ? ALLEGRO_FLIP_HORIZONTAL : 0;
	const ALLEGRO_COLOR tint = is_flashing() ? al_map_rgb(255, 80, 80) : al_map_rgb(255, 255, 255);
	// 以「底部中央」為軸旋轉：傾斜、搓動時底部都貼在地上，像真的橡皮擦在紙上推
	al_draw_tinted_scaled_rotated_bitmap(body, tint,
		w / 2, h, x + w / 2 + ox, y + h, 1, 1, angle, flags);

	// 衝刺的速度線：畫在背後
	if(state == State::CHARGE) {
		const double back = (dir > 0) ? x - 6 : x + w + 6;
		for(int i = 0; i < 3; ++i) {
			const double ly = y + h * (0.35 + 0.2 * i);
			Sketch::line(back, ly, back - dir * (18 + 6 * i), ly);
		}
	}

	// 橡皮屑：最後 20 幀淡出。Allegro 預設是「預乘 alpha」，所以 RGB 也要一起乘
	const int cw = al_get_bitmap_width(crumb_img), ch = al_get_bitmap_height(crumb_img);
	for(const Crumb &c : crumbs) {
		const float a = std::min(1.0f, c.life / 20.0f);
		al_draw_tinted_scaled_rotated_bitmap(crumb_img, al_map_rgba_f(a, a, a, a),
			cw / 2.0f, ch / 2.0f, c.x, c.y - ch / 2.0f, 1, 1, c.angle, 0);
	}
}
