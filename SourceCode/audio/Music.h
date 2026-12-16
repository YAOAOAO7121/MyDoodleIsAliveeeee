#ifndef MUSIC_H_INCLUDED
#define MUSIC_H_INCLUDED

/**
 * 背景音樂（12/15 第 10 步，取代 Game 裡的 menu_bgm / level_bgm）。
 *
 * 為什麼音樂用 ALLEGRO_AUDIO_STREAM，不用音效那種 ALLEGRO_SAMPLE？
 *   sample 要把整個檔案讀進記憶體：一首 3 分鐘的 wav 就有 35 MB，5 首加起來 160 MB，
 *   而且第一次播的時候要先讀完，Boss 半血換音樂的那一刻畫面會卡一下。
 *   stream 是「邊讀邊播」：每次只讀一小段到緩衝區，記憶體很小、開始播也幾乎不用等。
 *   音效很短、又常常同時播好幾個，所以音效還是用 sample（見 Sfx）。
 *
 * 換曲用「交叉淡化」：舊的 1 秒內慢慢變小、新的同時慢慢變大，不會突然切斷。
 * 要播的曲子如果已經在播，什麼都不做 —— 第 1 關接第 2 關用同一首，音樂就不會從頭來。
 */
namespace Music {
	enum class Track { NONE, MENU, LEVEL, CLOCKWORK, BOSS1, BOSS2, COUNT };

	void play(Track t);          // 換成這首（交叉淡化）。已經在播就不動
	void restart(Track t);       // 一定從頭播（例如重新開始一局）
	void stop();                 // 淡出，什麼都不播（結算畫面讓音效聽得清楚）
	void set_paused(bool p);     // 暫停選單：整首停住，回來從停的地方繼續
	void update();               // 每幀呼叫：處理淡入淡出、套用音量
	void shutdown();             // 關遊戲時釋放（要在關掉音效系統之前）
	Track current();             // 現在（或淡入中）是哪一首（測試用）

	Track for_stage(int stage, bool boss);   // 第幾關用哪一首：改這裡就能換配置
}

#endif
