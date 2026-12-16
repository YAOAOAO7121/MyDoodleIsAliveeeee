#include "ScribbleBug.h"
#include "../data/ImageCenter.h"
#include "../level/Level.h"
#include "../shapes/Rectangle.h"
#include <cmath>

namespace {
	constexpr char BODY_PATH[]  = "./assets/image/enemy/scribble_bug.png";
	constexpr char ANGER_PATH[] = "./assets/image/enemy/anger.png";
	constexpr double SPEED = 1.5;   // 每幀走幾 px
	constexpr int HP = 3;           // 要被打 3 發才會死
	constexpr int CONTACT_DAMAGE = 1;
	constexpr int BOIL_INTERVAL = 8; // 每 8 幀換一次抖動姿勢（約每秒 7.5 次）
}

ScribbleBug::ScribbleBug(double x, double left, double right, double from_y)
	: Enemy(x, 0, 0, 0, HP, CONTACT_DAMAGE), left(left), right(right) {
	ImageCenter *IC = ImageCenter::get_instance();
	body  = IC->get(BODY_PATH);
	anger = IC->get(ANGER_PATH);
	// 大小由圖片決定；腳踩地面
	w = al_get_bitmap_width(body);
	h = al_get_bitmap_height(body);
	stand_on_terrain(from_y);   // 地面、方塊頂或平台上都可以
}

void ScribbleBug::update() {
	++frame;
	tick_flash();
	if(update_airborne()) return;   // 被彈簧彈到空中：這一幀不走路

	// 巡邏：走到坑邊、平台邊緣或撞到地形就回頭；走到巡邏範圍的邊界也回頭
	const double nx = x + dir * SPEED;
	if(can_step_to(nx, dir)) x = nx;
	else                     dir = -dir;
	// 走出巡邏範圍就回頭。只改方向、不把 x 拉回邊界：
	// 被彈簧彈到範圍外的話，要自己走回來，不能瞬間移動（跟橡皮擦怪同一個寫法）
	if(x < left)            dir = 1;
	else if(x + w > right)  dir = -1;

	sync_hitbox();
}

void ScribbleBug::hit_wall(double wall_left, double wall_right) {
	// 往右走撞到 → 退到牆的左邊、改往左；往左走撞到 → 退到牆的右邊、改往右
	if(dir > 0) { x = wall_left - w; dir = -1; }
	else        { x = wall_right;    dir = 1;  }
	sync_hitbox();
}

void ScribbleBug::draw() {
	// 線條抖動：每隔幾幀在兩種微小的旋轉角度之間切換，模仿手繪動畫的 line boil
	const float angle = (((frame / BOIL_INTERVAL) % 2 == 0) ? 0.04f : -0.04f) + air_angle();   // 在空中會翻滾
	const int flags = (dir < 0) ? ALLEGRO_FLIP_HORIZONTAL : 0;
	// 受傷時染成紅色，一般時候不染色（白色 = 原色）
	const ALLEGRO_COLOR tint = is_flashing() ? al_map_rgb(255, 80, 80) : al_map_rgb(255, 255, 255);

	// 以圖片中心為軸旋轉，所以畫在 (x + w/2, y + h/2)
	al_draw_tinted_scaled_rotated_bitmap(body, tint,
		w / 2, h / 2, x + w / 2, y + h / 2, 1, 1, angle, flags);

	// 怒氣符號：在頭頂用 sin 上下彈跳
	const double bob = std::sin(frame * 0.15) * 3;
	al_draw_bitmap(anger,
		x + (w - al_get_bitmap_width(anger)) / 2,
		y - al_get_bitmap_height(anger) + 6 + bob, 0);
}
