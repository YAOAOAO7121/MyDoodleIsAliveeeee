#ifndef SFX_H_INCLUDED
#define SFX_H_INCLUDED

/**
 * 音效（12/15 第 10 步）。
 *
 * 遊戲各處只要說「發生了什麼事」：Sfx::play(Sfx::Id::JUMP)，不用知道檔名、音量。
 * 為什麼要多包這一層？如果每個地方都自己寫 SC->play("assets/sound/sfx/jump.wav")，
 * 之後換一個檔案、調一個音量，就要翻十幾個檔案找；現在全部集中在 Sfx.cpp 的一張表裡，改一行就好。
 *
 * 寫成 namespace + 檔案裡的 static 變數（跟 Burst、Debug 一樣）：全遊戲只需要一份，不用 new 物件。
 *
 * 安全設計：
 *  - 還沒 init()（例如測試程式沒有開音效）時，play() 什麼都不播，但還是會「記一筆」（played()），測試才查得到有沒有呼叫
 *  - 某個 wav 找不到：只有那個音效沒聲音，遊戲照樣跑（不會像 GAME_ASSERT 一樣直接關掉）
 */
enum class DoodleType;

namespace Sfx {
	enum class Id {
		// 戰鬥
		SHOOT_NORMAL, SHOOT_LANCE, SHOOT_SPREAD, SHOOT_BOUNCE, SHOOT_HOMING, INK_EMPTY,
		ENEMY_HIT, ENEMY_DOWN, BOSS_DOWN, PLAYER_HURT, PLAYER_DEATH, FALL_PIT,
		DRAWN_BREAK, PERFECT, BOSS_THROW, BOSS_CROSS, BOSS_PHASE2, RING_POP,
		PLANE_DIVE, ERASER_RUB, ERASED,
		// 移動與道具
		JUMP, LAND, SPRING, PICK_CHARCOAL, PICK_WHITEOUT, BOMB, SWAP_ERASE, SWAP_DRAW,
		// 畫畫
		DRAWN_MADE, DRAW_FAIL,
		// 介面、過關
		UI_MOVE, UI_OK, UI_BACK, UI_DENY, LEVEL_CLEAR, PAGE_FLIP, GAME_OVER, GAME_CLEAR, UNLOCK, HERO_DONE,
		// 塗鴉的家
		PET_HOP, PET_GRAB, PET_THROW, PET_NOTE, PET_HEART, PET_BANG, PET_QUESTION,
		DOOR_OPEN, DOOR_CLOSE, WHISTLE,
		BALL_KICK, BED_BOING,   // v2（12/15 晚上）：家具
		// 特殊地形與衝撞（12/21 第 13 步）
		DASH, WALL_TINK, WALL_CRACK, WALL_BREAK, SWITCH_HIT, GATE_OPEN, NO_DRAW, FLOOR_TEAR,
		// 打擊感（12/21 第 14 步）：彈反慢動作、Boss 斷成兩截、蓋 100 分印章
		SLOWMO, PEN_SNAP, STAMP,
		COUNT   // 放最後：它的值剛好等於上面有幾個，拿來開陣列
	};

	bool init();       // 載入全部音效（要在 SoundCenter::init() 之後）。回傳：是不是每個檔案都找到了
	void shutdown();   // 釋放（Game 解構時呼叫，要在關掉音效系統之前）

	// 介面、主角這種「一定聽得到」的聲音。pitch：1 = 原音高，2 = 高八度；pan：-1 左 … 0 中 … 1 右
	void play(Id id, float pitch = 1.0f, float pan = 0.0f);
	// 世界裡的聲音（敵人、畫的東西）：離鏡頭太遠就不播，在畫面左邊就從左聲道出來
	void play_at(Id id, double world_x, float pitch = 1.0f);

	// 畫線的沙沙聲：拿著筆的每一幀告訴它「這一幀筆移動了幾 px」。沒人告訴它的那一幀就會慢慢變小聲
	void pencil(double moved_px);

	void update();     // 每幀呼叫一次（不管什麼狀態）：冷卻倒數、沙沙聲淡出

	float body_pitch(DoodleType t);   // 體型 → 音高：高個子低一點、圓球高一點（跳躍、家裡的叫聲用）

	// 測試用：某個音效「被要求播放」了幾次（冷卻、太遠被略過的不算）
	int played(Id id);
	void reset_counts();
}

#endif
