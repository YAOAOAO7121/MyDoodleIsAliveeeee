#ifndef JUICE_H_INCLUDED
#define JUICE_H_INCLUDED

#include <allegro5/allegro.h>

/**
 * 打擊感（12/21 第 14 步）：畫面震動、停格、慢動作、鏡頭拉近。
 * 遊戲界叫它 "game juice"：規則一點都沒變，只是讓「打到了」「碎掉了」被感覺到。
 *
 * 四個效果都是「誰想要就呼叫一下」，不用知道別人有沒有也在叫：
 *   shake(8)      畫面震動，強度 = 最多偏幾 px。同時好幾個人叫，取最強的，之後慢慢變弱
 *   hitstop(4)    停格：世界停住 4 幀（打到的那一瞬間頓一下，就是格鬥遊戲的「卡肉感」）
 *   slowmo(24, 0.35)  慢動作：接下來 24 幀，世界只用 35% 的速度跑
 *   punch(1.08, 30, x, y)  鏡頭往世界座標 (x, y) 拉近 8%，30 幀內彈回來
 *
 * 為什麼停格、慢動作用「這一幀世界要不要走一步」（world_step）來做，而不是把每個東西的速度都乘 0.35？
 *   因為所有東西（主角、敵人、子彈、球、動畫計時器）都是「一幀走一步」寫的。
 *   只要在最上面決定「這一幀要不要讓世界走」，每個東西都自動變慢，一行都不用改。
 * 震動、拉近只改「怎麼看」（鏡頭變換），不改任何東西的位置：碰撞、滑鼠座標都不受影響。
 */
namespace Juice {
	void shake(double strength);
	void hitstop(int frames);
	void slowmo(int frames, double rate);
	void punch(double scale, int frames, double world_x, double world_y);

	void update();          // 每一個真實的幀呼叫一次（震動衰減、拉近彈回），不受停格影響
	bool world_step();      // 這一幀世界要不要前進？（停格中 / 慢動作沒輪到 = false）
	void apply(ALLEGRO_TRANSFORM &camera);   // 在鏡頭變換最後加上拉近和震動（Game 畫世界前呼叫）
	void reset();           // 換關、重來：全部歸零

	// 測試用
	double shake_amount();
	int hitstop_left();
	int slowmo_left();
	double zoom_now();
}

#endif
