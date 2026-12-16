#include "Paint.h"
#include <algorithm>

namespace {
	// 0 鉛筆灰、1 紅、2 橙、3 綠、4 藍、5 紫（都偏深一點，在白紙上才看得清楚）
	constexpr float RGB[Paint::COUNT][3] = {
		{ 0.27f, 0.27f, 0.27f },
		{ 0.85f, 0.18f, 0.18f },
		{ 0.95f, 0.50f, 0.10f },
		{ 0.20f, 0.62f, 0.25f },
		{ 0.18f, 0.40f, 0.85f },
		{ 0.55f, 0.25f, 0.75f },
	};
	constexpr const char *NAMES[Paint::COUNT] = { "Pencil", "Red", "Orange", "Green", "Blue", "Purple" };

	int unlocked_count = 0;
}

namespace Paint {
	ALLEGRO_COLOR color(int index, float alpha) {
		index = std::max(0, std::min(index, COUNT - 1));   // 存檔被改壞時，不在範圍內的編號當成最近的那一個
		return al_map_rgba_f(RGB[index][0] * alpha, RGB[index][1] * alpha, RGB[index][2] * alpha, alpha);
	}

	const char *name(int index) {
		return NAMES[std::max(0, std::min(index, COUNT - 1))];
	}

	int unlocked() { return unlocked_count; }
	void set_unlocked(int n) { unlocked_count = std::max(0, std::min(n, COUNT - 1)); }
	bool is_unlocked(int index) { return index >= 0 && index <= unlocked_count; }
}
