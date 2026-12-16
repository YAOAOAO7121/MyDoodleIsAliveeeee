#ifndef SWAPEFFECT_H_INCLUDED
#define SWAPEFFECT_H_INCLUDED

#include <memory>
#include "../doodle/Doodle.h"

/**
 * 換裝動畫（約 1 秒）：前半段橡皮擦把舊身體由左往右擦掉，後半段鉛筆把新身體由上往下畫出來。
 * 動畫中間那一幀，Game 會真的呼叫 Player::change_body()：
 * 所以前半段畫的「主角」是舊身體，後半段畫的是新身體，不用另外存兩張圖。
 *
 * 進度全部由 timer 算出來（第幾幀 → 擦到哪、畫到哪、橡皮屑掉到哪），不另外存粒子：
 * 同一個 timer 永遠畫出同一個畫面，好測試，也不會有「粒子忘了刪」的問題。
 */
class SwapEffect
{
public:
	static constexpr int FRAMES = 60;        // 總長：1 秒
	static constexpr int HALF = FRAMES / 2;  // 這一幀換身體

	void start(std::shared_ptr<Doodle> target);
	// 往前一幀。回傳 true = 剛好到一半，現在該換身體了（只會回傳一次）
	bool update();
	bool done() const { return timer >= FRAMES; }
	std::shared_ptr<Doodle> take_target() { return std::move(target); }
	void draw() const;   // 取代 player->draw()：要在鏡頭變換下呼叫（世界座標）

private:
	int timer = 0;
	std::shared_ptr<Doodle> target;   // 要換上的那一隻
};

#endif
