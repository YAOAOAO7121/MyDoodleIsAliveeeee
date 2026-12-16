#ifndef DEBUG_H_INCLUDED
#define DEBUG_H_INCLUDED

/**
 * Debug 模式（F1 開關）：開發、Demo 時用的工具，玩家正常玩不會碰到。
 *   畫面：碰撞框（主角綠、敵人紅、地形藍、畫的物件紫、子彈橘、道具黃）＋ 50 px 格線和欄列編號
 *   作弊：G 無敵、I 無限炭粉、H 補滿血、U 解鎖全部關卡和顏料
 *   生成與傳送：Z/X/C 在滑鼠位置生塗鴉蟲／橡皮擦怪／紙飛機，V/B/N 生炭粉罐／立可白／炸彈，
 *              T 把主角傳送到滑鼠位置，1～6 直接跳到第 N 關
 *
 * 為什麼寫成 namespace + 幾個函式，不寫成類別？
 * Debug 狀態全遊戲只有一份，而且 Player、Game 好幾個地方都要問「現在是不是無敵？」，
 * 用 Debug::god() 問就好，不用把一個 Debug 物件傳來傳去。
 */
namespace Debug {
	bool on();                 // Debug 模式開著嗎
	bool god();                // 無敵（不扣血，掉坑也不扣）
	bool infinite_ink();       // 無限炭粉

	// Game 每幀呼叫（只在關卡中）。處理作弊、生成、傳送；回傳要求的動作，由 Game 去做
	struct Request {
		int stage = 0;             // 想跳到第幾關（0 = 不跳）
		bool unlock_all = false;   // 解鎖全部關卡和顏料（要存檔，所以交給 Game）
	};
	void toggle();             // F1
	Request update();
	void draw_world();         // 碰撞框和格線（世界座標，鏡頭變換之下）
	void draw_screen();        // 右下角的說明和目前開著的作弊（螢幕座標）
}

#endif
