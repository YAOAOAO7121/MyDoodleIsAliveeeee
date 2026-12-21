#include "Enemy.h"
#include "../shapes/Rectangle.h"
#include "../terrain/Terrain.h"
#include "../data/DataCenter.h"
#include <algorithm>

namespace {
	constexpr int HIT_FLASH_FRAMES = 8;   // 受傷閃爍幾幀
	constexpr double AIR_GRAVITY   = 0.6;   // 跟主角一樣的重力
	constexpr float  AIR_SPIN      = 0.12f; // 在空中每幀翻多少（弧度）
	// 編號：每 new 一隻就 +1，永遠不會重複（就算前面的敵人已經被刪掉了）
	int next_id() { static int counter = 0; return ++counter; }
}

Enemy::Enemy(double x, double y, double w, double h, int hp, int contact_damage)
	: x(x), y(y), w(w), h(h), id(next_id()), hp(hp), contact_damage(contact_damage) {
	shape = std::make_unique<Rectangle>(x, y, x + w, y + h);
}

void Enemy::take_damage(int dmg) {
	if(!alive) return;
	hp -= dmg;
	hit_flash = HIT_FLASH_FRAMES;
	if(hp <= 0) alive = false;   // 只標記，真正移除交給 OperationCenter（倒下的聲音也在那裡播）
	else Sfx::play_at(Sfx::Id::ENEMY_HIT, x + w / 2);   // 還活著：「啪」一下
}

bool Enemy::can_step_to(double nx, int dir) const {
	const double feet = y + h;
	// 1. 前腳：往右走看右下角、往左走看左下角。底下沒東西 = 再走就掉下去了
	const double front = (dir > 0) ? nx + w : nx;
	if(!Terrain::any_support(front, feet)) return false;
	// 2. 身體：走過去之後會不會卡進實心地形？
	//    矩形的底只算到 feet - 1：腳底剛好貼著地面不算「撞到」，不然地面本身就會擋住自己
	if(Terrain::any_solid(nx, y, nx + w, feet - 1)) return false;
	return true;
}

void Enemy::stand_on_terrain(double from_y) {
	y = Terrain::surface_below(x + w / 2, from_y) - h;
	shape = std::make_unique<Rectangle>(x, y, x + w, y + h);
}

void Enemy::sync_hitbox() {
	shape->update_center_x(x + w / 2);
	shape->update_center_y(y + h / 2);
}

void Enemy::launch(double vx, double vy) {
	airborne = true;
	air_vx = vx;
	air_vy = vy;
}

bool Enemy::update_airborne() {
	if(!airborne) return false;
	DataCenter *DC = DataCenter::get_instance();
	const double prev_feet = y + h;
	air_vy += AIR_GRAVITY;

	// 1. 水平：撞到實心地形（方塊、地面的側面）就彈回來一點，不要卡進牆裡
	const double nx = x + air_vx;
	if(Terrain::any_solid(nx, y, nx + w, y + h - 1)) air_vx = -air_vx * 0.5;
	else x = nx;
	x = std::max(0.0, std::min(x, DC->world_w - w));

	// 2. 垂直：往上撞到天花板就停止上升
	const double ny = y + air_vy;
	if(air_vy < 0 && Terrain::any_solid(x, ny, x + w, y)) air_vy = 0;
	else y = ny;
	air_spin += (air_vx >= 0 ? AIR_SPIN : -AIR_SPIN);

	// 3. 落地：往下掉、這一幀腳底穿過某塊地形的上緣（跟 DrawnBall 一樣的判斷）
	//    用身體中心的 x 找腳底下的地形：坑裡沒有地形，所以掉在坑上就會一直往下掉
	if(air_vy > 0) {
		const double cx = x + w / 2, feet = y + h;
		for(auto &t : DC->terrain) {
			if(t->is_removed() || !t->is_floor()) continue;   // 碎掉的牆、禁畫區、開關都接不住
			if(cx < t->get_left() || cx > t->get_right()) continue;
			if(prev_feet <= t->get_top() + 0.5 && feet >= t->get_top()) {
				y = t->get_top() - h;
				airborne = false;
				air_spin = 0;
				break;
			}
		}
	}

	// 4. 掉出世界下方 = 掉進坑：直接打倒（會照常加分、掉道具，因為死掉一律經過 OperationCenter::_remove_dead）
	if(y > DC->world_h) take_damage(hp);
	sync_hitbox();
	return true;   // 這一幀在空中（剛落地的這一幀也算：下一幀才開始走路）
}
