#include "Juice.h"
#include "../data/DataCenter.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr double SHAKE_DECAY = 0.85;   // 每幀剩下 85%：強度 8 大約 0.3 秒就看不出來了
	constexpr double SHAKE_MAX   = 14;     // 再怎麼疊也不超過這麼多（太大會看不清楚、頭暈）

	double shake_now = 0;
	unsigned shake_seed = 1;
	int stop = 0;                // 停格還剩幾幀
	int slow = 0;                // 慢動作還剩幾幀
	double slow_rate = 1;
	double slow_acc = 0;         // 慢動作的「累積」：每幀加 rate，滿 1 才讓世界走一步
	double punch_scale = 1;      // 這次拉近的最大倍率
	int punch_len = 0, punch_t = 0;
	double punch_x = 0, punch_y = 0;

	// 很便宜的亂數（-1～1）：震動不需要多好的亂數，只要每幀不一樣
	double jitter() {
		shake_seed = shake_seed * 1103515245u + 12345u;
		return ((shake_seed >> 8) & 0xFFFF) / 32767.5 - 1.0;
	}
}

namespace Juice {

void shake(double strength) {
	shake_now = std::min(SHAKE_MAX, std::max(shake_now, strength));   // 取最強的，不是加起來
}

void hitstop(int frames) {
	stop = std::max(stop, frames);   // 同一幀打死三隻：停 4 幀就好，不要停 12 幀
}

void slowmo(int frames, double rate) {
	slow = std::max(slow, frames);
	slow_rate = rate;
}

void punch(double scale, int frames, double world_x, double world_y) {
	punch_scale = scale;
	punch_len = punch_t = frames;
	punch_x = world_x;
	punch_y = world_y;
}

void update() {
	shake_now *= SHAKE_DECAY;
	if(shake_now < 0.3) shake_now = 0;
	if(punch_t > 0) --punch_t;
}

bool world_step() {
	if(stop > 0) { --stop; return false; }
	if(slow > 0) {
		--slow;
		slow_acc += slow_rate;
		if(slow_acc >= 1) { slow_acc -= 1; return true; }
		return false;
	}
	slow_acc = 0;
	return true;
}

double zoom_now() {
	if(punch_t <= 0 || punch_len <= 0) return 1.0;
	// 一開始最近，然後用平滑的曲線退回 1：k 從 1 走到 0，(k²) 讓「拉近」停留久一點再放開
	const double k = static_cast<double>(punch_t) / punch_len;
	return 1.0 + (punch_scale - 1.0) * k * k;
}

void apply(ALLEGRO_TRANSFORM &camera) {
	DataCenter *DC = DataCenter::get_instance();
	// 1. 拉近：以「焦點在螢幕上的位置」為中心放大（先移到原點、放大、再移回去）
	const double z = zoom_now();
	if(z != 1.0) {
		const float fx = static_cast<float>((punch_x - DC->camera_x) * DC->zoom);
		const float fy = static_cast<float>((punch_y - DC->camera_y) * DC->zoom);
		al_translate_transform(&camera, -fx, -fy);
		al_scale_transform(&camera, static_cast<float>(z), static_cast<float>(z));
		al_translate_transform(&camera, fx, fy);
	}
	// 2. 震動：整個世界往隨機方向偏一點點（HUD 是另外畫的，不會跟著震）
	if(shake_now > 0)
		al_translate_transform(&camera, static_cast<float>(jitter() * shake_now), static_cast<float>(jitter() * shake_now));
}

void reset() {
	shake_now = 0;
	stop = slow = 0;
	slow_acc = 0;
	punch_t = punch_len = 0;
}

double shake_amount() { return shake_now; }
int hitstop_left() { return stop; }
int slowmo_left() { return slow; }

}
