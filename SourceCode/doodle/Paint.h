#ifndef PAINT_H_INCLUDED
#define PAINT_H_INCLUDED

#include <allegro5/allegro.h>

/**
 * 顏料：畫角色時可以選的顏色。
 * 編號 0 是鉛筆（一開始就有），1～5 是彩色顏料，每通過一關解鎖下一色：
 *   第 1 關 → 紅、第 2 關 → 橙、第 3 關 → 綠、第 4 關 → 藍、第 5 關 → 紫。
 * 加上鉛筆的灰色，剛好排成一道彩虹。（黃色在白紙上幾乎看不見，所以用綠和紫代替）
 *
 * 每一筆只存「顏料編號」，不存 ALLEGRO_COLOR：
 * 存檔時寫一個整數就好，以後想調顏色也只要改這裡，存過的角色會一起變。
 */
namespace Paint {
	constexpr int COUNT = 6;          // 鉛筆 + 5 種顏料
	constexpr int PENCIL = 0;

	// 第 index 號顏料的顏色。alpha 小於 1 時會先乘進 rgb（Allegro 預設是 premultiplied alpha）
	ALLEGRO_COLOR color(int index, float alpha = 1.0f);
	const char *name(int index);      // 英文名稱（字型不支援中文）

	// 已經解鎖到第幾號：0 = 只有鉛筆，5 = 全部。存在這裡而不是 Game，是因為畫布、翻頁畫面、存檔都要讀它
	int unlocked();
	void set_unlocked(int n);         // 會夾在 0 ~ COUNT-1 之間
	bool is_unlocked(int index);
}

#endif
