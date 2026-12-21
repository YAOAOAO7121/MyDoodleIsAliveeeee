#ifndef FONTCENTER_H_INCLUDED
#define FONTCENTER_H_INCLUDED

#include <array>
#include <map>
#include <allegro5/allegro_font.h>

// fixed settings
namespace FontSize
{
	static constexpr int SMALL = 12, MEDIUM = 24, LARGE = 36;
	static constexpr std::array<int, 3> list({
		FontSize::SMALL, FontSize::MEDIUM, FontSize::LARGE
	});
};

/**
 * @brief Stores and manages fonts.
 * @details While FontCenter is initializing, it will use the fixed settings to create ALLEGRO_FONT* instances and store them. The created font instances will be stored in map and use font size as the key.
 */
class FontCenter
{
public:
	static FontCenter *get_instance() {
		static FontCenter FC;
		return &FC;
	}
	~FontCenter();
	void init();
	// 全螢幕變清楚：畫面縮放變成 k 倍時，重新載入一份「k 倍大」的字型給 Text::draw 用
	void rebuild_sharp(float k);
	const ALLEGRO_FONT *sharp(const ALLEGRO_FONT *font) const;   // 某個字型的放大版（沒有就回傳 nullptr）
	float sharp_factor() const { return sharp_k; }
public:
	// 12/14 換成使用者挑的手繪字型。成員名稱沿用舊的，這樣其他 40 幾個地方一行都不用改：
	//   caviar_dreams：大標題（LARGE）用 Krayola Sketch（蠟筆斜線填色的粗體），其他大小用 Pencilant Script
	//   courier_new  ：說明文字、HUD，用 Pencilant Script（12/21 從 Folktale / Comic_hand 換過來）
	// 手寫字型可能缺一些符號，所以每個字型都設了 Courier 當「備用字型」：缺的字自動用它畫
	std::map<int, ALLEGRO_FONT*> caviar_dreams;
	std::map<int, ALLEGRO_FONT*> courier_new;
private:
	std::map<int, ALLEGRO_FONT*> fallback;   // 備用字型（Courier），只給上面兩組借字用
	// 每個字型是怎麼載入的（重新載入放大版時要用）
	struct Spec { const char *path; int px; int fallback_px; };
	std::map<const ALLEGRO_FONT*, Spec> specs;
	std::map<const ALLEGRO_FONT*, ALLEGRO_FONT*> sharp_fonts;   // 原本的字型 → 放大版
	std::map<int, ALLEGRO_FONT*> sharp_fallback;                // 放大版用的備用字型（key = 像素大小）
	float sharp_k = 1;
	void clear_sharp();
	FontCenter() {}
};

#endif
