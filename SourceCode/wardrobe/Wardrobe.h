#ifndef WARDROBE_H_INCLUDED
#define WARDROBE_H_INCLUDED

#include <memory>
#include <vector>
#include "../doodle/Roster.h"
#include "../doodle/ShapeClassifier.h"

/**
 * 換裝選單：在換裝站按 E 打開。一排卡片 = 收藏裡的每一隻角色，後面是「+ 畫新的」和「HOME 從家裡帶一隻」（12/15）。
 * 只負責「選」：讀鍵盤滑鼠、畫卡片，選好了回傳一個 Action 給 Game。
 * 真正的換身體、進畫布，由 Game 依 Action 去做（選單不碰主角，也不改收藏）。
 *
 * 兩種模式：
 *   一般模式  ：選一隻穿上，或選「+」去畫新的
 *   替換模式  ：收藏已經滿 6 隻、又畫了新的 → 選一隻舊的被替換（第 0 隻主角不能選）
 */
class Wardrobe
{
public:
	enum class Action {
		NONE,       // 這一幀沒做決定
		CLOSE,      // 關掉選單，回到關卡（什麼都沒換）
		WEAR,       // 穿上 chosen() 那一隻
		DRAW_NEW,   // 去畫新的
		FROM_HOME,  // 打開塗鴉的家，挑一隻帶進這一局（12/15）
		REPLACE,    // 替換模式：用新畫的換掉 chosen() 那一隻
		DISCARD,    // 替換模式：不換了，新畫的丟掉
	};

	void open(const Roster &roster, const Doodle *wearing);                  // 一般模式
	void open_replace(const Roster &roster, std::shared_ptr<Doodle> drawn);  // 替換模式
	Action update(const Roster &roster);
	void draw(const Roster &roster, const Doodle *wearing) const;

	int chosen() const { return cursor; }
	bool replacing() const { return replace_mode; }
	std::shared_ptr<Doodle> take_pending() { return std::move(pending); }   // 交出新畫的那一隻

private:
	int card_count(const Roster &roster) const;          // 一般模式多兩張：「+」和「HOME」
	bool is_new_card(const Roster &roster, int i) const { return !replace_mode && i == roster.size(); }
	bool is_home_card(const Roster &roster, int i) const { return !replace_mode && i == roster.size() + 1; }
	void card_rect(int i, int n, float &x, float &y) const;   // 第 i 張卡片的左上角
	int card_under_mouse(int n) const;                   // 滑鼠底下是第幾張（沒有 = -1）
	Action decide(const Roster &roster);                 // 這一幀的鍵盤、滑鼠 → 動作（update() 再依結果播音效）
	Action confirm(const Roster &roster);                // 按 Enter 或點卡片：決定要做什麼
	void cache_traits(const Roster &roster);

	int cursor = 0;
	bool replace_mode = false;
	std::shared_ptr<Doodle> pending;                 // 替換模式：剛畫好、等著放進收藏的那一隻
	std::vector<const DoodleTraits *> traits;        // 每隻的能力值：打開時算一次，不用每幀重新辨識形狀
	const DoodleTraits *pending_traits = nullptr;
	int locked_flash = 0;                            // 替換模式下想換掉主角：鎖頭閃幾幀
	double last_mouse_x = -1, last_mouse_y = -1;     // 滑鼠有移動才用滑鼠選，否則鍵盤選好的會被蓋掉
};

#endif
