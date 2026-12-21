#ifndef GAME_H_INCLUDED
#define GAME_H_INCLUDED

#include <allegro5/allegro.h>
#include <allegro5/allegro_audio.h>
#include <memory>
#include "doodle/DoodleCanvas.h"
#include "level/Level.h"
#include "doodle/FieldDrawer.h"
#include "doodle/Roster.h"
#include "wardrobe/Wardrobe.h"
#include "wardrobe/SwapEffect.h"
#include "save/SaveBook.h"
#include "home/DoodleHome.h"
#include "ui/Menu.h"

/**
 * @brief Main class that runs the whole game.
 * @details All game procedures must be processed through this class.
 */
class Game
{
public:
	void execute();
public:
	Game(bool testMode = false);
	~Game();
	void game_init();
	bool game_update();
	void game_draw();
private:
	/**
	 * @brief States of the game process in game_update.
	 * @see Game::game_update()
	 */
	enum class STATE {
		START,       // 開遊戲：播選單音樂 -> MENU
		MENU,        // 主選單：Start / Stages / Doodle Home / About / Fullscreen / Exit
		ABOUT,       // 操作說明 -> MENU
		STAGES,      // 選關：只能選玩到過的關 -> DRAW
		HOME,        // 塗鴉的家（12/15 取代儲存簿畫面）：冒險／放生／換裝站挑一隻／家裡滿了搬家
		DRAW,        // 畫主角 -> LEVEL
		LEVEL, // -> PAUSE, END
		PAUSE,       // Esc：暫停選單（繼續／音量／回主選單）-> LEVEL / MENU
		GAME_OVER,   // 結算：Retry -> LEVEL，Main Menu -> MENU
		LEVEL_CLEAR, // 碰到終點：翻頁動畫，播完 -> 下一關的 LEVEL
		GAME_CLEAR,  // 打倒 Boss：Victory 結算 -> DRAW（再畫一隻重玩）/ MENU
		WARDROBE,    // 換裝站按 E：換裝選單，世界停住 -> LEVEL / REDRAW / SWAP
		REDRAW,      // 換裝選單選「+」：畫新的身體 -> SWAP，或收藏滿了 -> WARDROBE（選一隻替換）
		SWAP,        // 換裝動畫 1 秒（擦掉 → 畫出來），播完 -> LEVEL
		END
	};
	STATE state;
	ALLEGRO_EVENT event;
	ALLEGRO_BITMAP *game_icon;
private:
	ALLEGRO_DISPLAY *display;
	ALLEGRO_TIMER *timer;
	ALLEGRO_EVENT_QUEUE *event_queue;

	// 全螢幕（12/14 改）：backbuffer 跟螢幕一樣多像素，畫的時候乘上基礎縮放（見 render/Render.h），
	// 最後 1:1 貼到視窗上（太寬的螢幕左右留邊）
	ALLEGRO_BITMAP *backbuffer = nullptr;
	bool fullscreen = false;
	void toggle_fullscreen();       // F11：視窗 ⇄ 全螢幕
	void apply_layout(bool force = false);   // 視窗大小變了：重算縮放、重建 backbuffer、重載銳利字型
	void present();                 // 把 backbuffer 貼到視窗，再 flip

	// 快速點按不漏掉（12/14 改）：畫面卡的時候，「按下」和「放開」可能在兩次 update 之間就都到了，
	// game_update 一次都沒看到按鍵是 true，那一下就被吃掉。所以「這一輪 update 還沒看過」的按鍵，
	// 放開先記著，等 update 跑完一次才真的放開。
	bool key_fresh[ALLEGRO_KEY_MAX] = {};           // 按下後還沒被 update 看過
	bool key_release_later[ALLEGRO_KEY_MAX] = {};   // 已經放開，但要等 update 看過才放
	bool mouse_fresh[ALLEGRO_MOUSE_MAX_EXTRA_AXES] = {};
	bool mouse_release_later[ALLEGRO_MOUSE_MAX_EXTRA_AXES] = {};
	void settle_input();            // update 跑完後呼叫：把延後的放開補上

	// 換關
	int current_level = 1;
	ALLEGRO_BITMAP *page_snapshot = nullptr;   // 舊關卡最後一幀的截圖：翻頁時被翻走的那一頁
	int flip_timer = 0;
	void draw_page_flip();

	// 背景音樂：12/15 起交給 audio/Music（每一關用哪首、Boss 半血換曲、淡入淡出都在那裡）
	void play_menu_bgm();     // 換成選單音樂（交叉淡化）
	void play_level_bgm();    // 新的一局：這一關的音樂從頭播
	void apply_volume();      // 把 DataCenter 裡的音效音量交給 SoundCenter（音樂音量 Music 每幀自己讀）

	// 選單
	Menu main_menu, pause_menu, result_menu;
	void go_menu();                 // 回主選單（從暫停、結算畫面都會用到）
	void open_pause();
	void open_result(bool victory); // GAME_OVER / GAME_CLEAR 的選項
	void update_pause_labels();     // 音量數字變了，選單上的字也要跟著變
	void draw_title_screen();
	void draw_about();
	void draw_result(const char *title, bool victory);
	void draw_score();              // 關卡中右上角：分數和時間

	// 儲存簿（存檔）＋ 塗鴉的家（畫面）：資料在 book，家只負責顯示和操作，改存檔都在 Game 這裡做
	SaveBook book;
	DoodleHome home;
	STATE home_back = STATE::MENU;  // 家裡按 Back 回到哪裡（MENU / DRAW / WARDROBE）
	std::shared_ptr<Doodle> stage_hero;    // 從主選單的家挑好去冒險的那隻：選關畫面選好就直接出發，不用再畫
	std::shared_ptr<Doodle> move_in_hero;  // 開局畫好、但家裡滿了：搬家結束後用牠開始這一局（不管有沒有搬進家）
	std::vector<std::shared_ptr<Doodle>> newcomers;   // 換裝站畫的、家裡滿了還沒搬進去的：這一局結束時再處理
	STATE after_move_in = STATE::MENU;     // 一局結束時的搬家：全部處理完要去哪（MENU 或 DRAW）
	void open_home(DoodleHome::Mode mode, STATE back);
	void update_home();
	bool settle_newcomers(STATE next);     // 一局結束：還沒搬進家的先放空格；放不下就打開家讓玩家選（回傳 true）
	void after_moving();                   // 搬家（MOVE_IN）結束之後
	void take_from_home(std::shared_ptr<Doodle> d);   // 換裝站：從家裡帶一隻進這一局

	// 顏料：過關解鎖新的一色，關卡開頭顯示「New paint!」幾秒
	int new_paint = 0;
	int paint_banner = 0;
	bool world_moving = true;   // 這一幀世界有沒有走（停格、慢動作時是 false，OC 就不更新）

	void begin_run(std::shared_ptr<Doodle> hero);   // 用這隻當主角，從 start_stage 開始新的一局
	void keep_in_book(std::shared_ptr<Doodle> d);   // 畫好的角色自動存進儲存簿

	// 選關
	int start_stage = 1;            // 這一局從第幾關開始（主選單 Start = 1，選關畫面選的那關）
	int stage_sel = 0;              // 選關畫面選到第幾格（0 = 第 1 關）
	std::vector<std::string> stage_titles;   // 每一關的名稱（從關卡檔的 TITLE 讀來，開遊戲時讀一次）
	void update_stages();
	void draw_stages();
	DoodleCanvas canvas;
	// 換裝站
	Roster roster;           // 畫過的每一隻角色（第 0 隻 = 開局畫的主角）
	Wardrobe wardrobe;       // 換裝選單
	SwapEffect swap;         // 換裝動畫
	void start_swap(std::shared_ptr<Doodle> target);   // 開始播換裝動畫，播到一半才真的換
	Level level;
	FieldDrawer field_drawer;   // 關卡中用左鍵畫東西
	void start_level();   // 清空場上、主角回到出生點、放好敵人
};

#endif