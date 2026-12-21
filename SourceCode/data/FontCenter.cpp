#include "FontCenter.h"
#include <allegro5/allegro_ttf.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

// fixed settings
namespace FontSetting {
	// 12/21 換字型：標題 Folktale → Krayola Sketch（蠟筆斜線填色）、一般文字 Comic_hand → Pencilant Script（鉛筆手寫）。
	// Krayola Sketch 是試用版：只能個人、非營利使用（課堂作業 OK）；Pencilant 是 SIL OFL 免費字型。授權檔都在 assets/font/
	const char title_font_path[]    = "./assets/font/KrayolaSketch-Regular.otf";   // 大標題
	const char hand_font_path[]     = "./assets/font/PencilantScript.ttf";         // 一般文字
	const char fallback_font_path[] = "./assets/font/courbd.ttf";                  // 備用：補手寫字型沒有的符號
	// 手寫字型同樣的點數看起來大小不一樣，乘上這個倍數。
	// Pencilant 1.05 倍時，一行字的寬度比原本 Comic_hand × 1.2 還窄一點 → 按鈕、選單的排版不會被撐爆
	constexpr float HAND_SCALE = 1.05f;
	constexpr int   HAND_MIN   = 20;     // 手寫字太小會糊成一團：最小 20 px
}

namespace {
	// 載入字型；失敗就印出哪個檔案，然後改用備用字型（不要讓遊戲因為少一個字型檔就當掉）
	ALLEGRO_FONT *load(const char *path, int size, ALLEGRO_FONT *fallback) {
		ALLEGRO_FONT *f = al_load_ttf_font(path, size, 0);
		if(!f) {
			std::fprintf(stderr, "[FontCenter] cannot load %s\n", path);
			return nullptr;
		}
		if(fallback) al_set_fallback_font(f, fallback);   // 這個字型沒有的字，就去 fallback 找
		return f;
	}
}

void
FontCenter::init() {
	for(const int &fs : FontSize::list) {
		const int hand = std::max(FontSetting::HAND_MIN, static_cast<int>(fs * FontSetting::HAND_SCALE));
		fallback[fs] = al_load_ttf_font(FontSetting::fallback_font_path, fs, 0);
		ALLEGRO_FONT *title = (fs == FontSize::LARGE) ? load(FontSetting::title_font_path, fs, fallback[fs]) : nullptr;
		ALLEGRO_FONT *body1 = load(FontSetting::hand_font_path, hand, fallback[fs]);
		ALLEGRO_FONT *body2 = load(FontSetting::hand_font_path, hand, fallback[fs]);
		caviar_dreams[fs] = title ? title : (body1 ? body1 : fallback[fs]);
		courier_new[fs] = body2 ? body2 : fallback[fs];
		// 記下來：之後重新載入放大版要知道「哪個檔案、多大」
		specs[caviar_dreams[fs]] = title ? Spec{ FontSetting::title_font_path, fs, fs }
		                         : body1 ? Spec{ FontSetting::hand_font_path, hand, fs }
		                                 : Spec{ FontSetting::fallback_font_path, fs, 0 };
		specs[courier_new[fs]] = body2 ? Spec{ FontSetting::hand_font_path, hand, fs }
		                               : Spec{ FontSetting::fallback_font_path, fs, 0 };
		// 大標題用了標題字型，多載的那一份手寫字型就用不到了
		if(title && body1) al_destroy_font(body1);
	}
}

void
FontCenter::clear_sharp() {
	for(auto &[orig, f] : sharp_fonts) if(f) al_destroy_font(f);
	for(auto &[px, f] : sharp_fallback) if(f) al_destroy_font(f);
	sharp_fonts.clear();
	sharp_fallback.clear();
}

void
FontCenter::rebuild_sharp(float k) {
	if(std::fabs(k - sharp_k) < 1e-3 && (k <= 1.01f || !sharp_fonts.empty())) return;   // 沒變就不用重載
	clear_sharp();
	sharp_k = k;
	if(k <= 1.01f) return;   // 視窗模式不需要放大版
	for(auto &[orig, sp] : specs) {
		ALLEGRO_FONT *fb = nullptr;
		if(sp.fallback_px > 0) {
			const int fpx = static_cast<int>(std::lround(sp.fallback_px * k));
			if(!sharp_fallback.count(fpx))
				sharp_fallback[fpx] = al_load_ttf_font(FontSetting::fallback_font_path, fpx, 0);
			fb = sharp_fallback[fpx];
		}
		sharp_fonts[orig] = load(sp.path, static_cast<int>(std::lround(sp.px * k)), fb);
	}
}

const ALLEGRO_FONT *
FontCenter::sharp(const ALLEGRO_FONT *font) const {
	auto it = sharp_fonts.find(font);
	return it == sharp_fonts.end() ? nullptr : it->second;
}

FontCenter::~FontCenter() {
	clear_sharp();
	// 同一個字型指標可能同時放在兩組裡（載入失敗、改用備用字型時），只能刪一次
	std::map<ALLEGRO_FONT*, bool> done;
	for(auto *group : { &caviar_dreams, &courier_new, &fallback })
		for(auto &[size, font] : *group)
			if(font && !done[font]) { done[font] = true; al_destroy_font(font); }
}
