#ifndef MENU_H_INCLUDED
#define MENU_H_INCLUDED

#include <string>
#include <vector>
#include <allegro5/allegro_font.h>

/**
 * 直排的文字選單：主選單、暫停選單、結算畫面都用它。
 *   W / S（或上下鍵）移動、Enter / 空白鍵選擇；滑鼠移上去就選到，左鍵點一下就選擇。
 *   A / D（或左右鍵）：給「音量」這種可以調整的項目用，adjust() 會回傳 -1 或 +1。
 *
 * 選單只負責「選」，選了之後要做什麼由 Game 決定（跟 Wardrobe 回傳 Action 是同一個想法）：
 * 這樣同一個 Menu 類別可以用在好幾個畫面，不用每個畫面都寫一次「上下移動、滑鼠判斷」。
 */
class Menu
{
public:
	// 換一組項目；選取回到第一項。cy = 第一項文字的中心 y，gap = 每項之間的距離
	void set(const std::vector<std::string> &labels, float cx, float top, float gap = 52);
	void set_label(int i, const std::string &label) { labels.at(i) = label; }
	// 這一項可以左右調整（例如音量）：滑鼠點它的左邊／右邊 = 往左／往右調，不算「選擇」
	void set_adjustable(int i) { adjustable.at(i) = true; }
	void recenter(float new_cx) { cx = new_cx; }   // 視窗變寬變窄時（全螢幕），選單跟著移到中間

	int update();                  // 這一幀選了第幾項；沒選就回傳 -1（順便播選單音效）
	int adjust() const { return adj; }       // 這一幀對「目前這一項」按了左(-1)或右(+1)，沒按是 0
	int selected() const { return sel; }
	void draw(ALLEGRO_FONT *font, ALLEGRO_COLOR color) const;

private:
	int pick();                                    // update() 真正的判斷（不發聲）
	bool hit(int i, double mx, double my) const;   // 滑鼠在不在第 i 項的範圍裡

	std::vector<std::string> labels;
	std::vector<bool> adjustable;
	float cx = 400, top = 300, gap = 52;
	int sel = 0;
	int adj = 0;
	double last_mx = -1, last_my = -1;   // 滑鼠真的有移動才改選取，不然鍵盤選好的會被停著的滑鼠搶走
};

#endif
