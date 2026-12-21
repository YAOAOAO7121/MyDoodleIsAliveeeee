#include "Game.h"
#include "render/Render.h"
#include "Utils.h"
#include "data/DataCenter.h"
#include "data/OperationCenter.h"
#include "data/SoundCenter.h"
#include "audio/Sfx.h"
#include "audio/Music.h"
#include "data/ImageCenter.h"
#include "data/FontCenter.h"
#include "doodle/Sketch.h"
#include "doodle/Paint.h"
#include "devtools/Debug.h"
#include "render/Render.h"
#include "doodle/ShapeClassifier.h"
#include "effect/Juice.h"

#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_ttf.h>
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_acodec.h>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <string>
#include <fstream>

// fixed settings
constexpr char game_icon_img_path[] = "./assets/image/game_icon.png";
// 背景音樂的檔名搬到 audio/Music.cpp，音效的檔名在 audio/Sfx.cpp
constexpr int  FLIP_FRAMES = 50;           // 翻頁動畫幾幀（約 0.8 秒）
namespace { std::string read_stage_title(int n); }   // 定義在檔案後面（選關用）
constexpr int  LEVEL_CLEAR_SCORE = 500;     // 過一關加幾分
constexpr int  PAINT_BANNER_FRAMES = 240;  // 「New paint!」顯示幾幀（含翻頁的時間）
constexpr bool START_FULLSCREEN = false;  // 一開遊戲是視窗；想全螢幕玩再按 F11（之後選單也會有按鈕）

/**
 * @brief Game entry.
 * @details The function processes all allegro events and update the event state to a generic data storage (i.e. DataCenter).
 * For timer event, the game_update and game_draw function will be called if and only if the current is timer.
 */
void
Game::execute() {
	DataCenter *DC = DataCenter::get_instance();
	// main game loop
	bool run = true;
	while(run) {
		// process all events here
		al_wait_for_event(event_queue, &event);
		switch(event.type) {
			case ALLEGRO_EVENT_TIMER: {
				run &= game_update();
				settle_input();
				// 畫面比較吃效能（全螢幕像素是視窗的好幾倍）：如果這一幀還沒畫，下一個 timer 就已經在排隊，
				// 代表畫太慢了，這一幀先不畫、直接去追進度。遊戲速度維持每秒 60 次 update，按鍵也不會越積越慢
				if(al_is_event_queue_empty(event_queue))
					game_draw();
				break;
			} case ALLEGRO_EVENT_DISPLAY_CLOSE: { // stop game
				run = false;
				break;
			} case ALLEGRO_EVENT_DISPLAY_RESIZE: {
				// 視窗大小變了（切換全螢幕、或拖拉視窗邊框）：告訴 Allegro「我知道了」，它才會真的換尺寸
				al_acknowledge_resize(display);
				break;
			} case ALLEGRO_EVENT_KEY_DOWN: {
				DC->key_state[event.keyboard.keycode] = true;
				key_fresh[event.keyboard.keycode] = true;
				// F11 放在這裡、不放在 game_update：它跟遊戲狀態無關，畫角色、關卡、暫停時都要能切換
				if(event.keyboard.keycode == ALLEGRO_KEY_F11)
					toggle_fullscreen();
				break;
			} case ALLEGRO_EVENT_KEY_UP: {
				// 這次按下還沒被 update 看過 → 先別放開，等 settle_input()
				if(key_fresh[event.keyboard.keycode]) key_release_later[event.keyboard.keycode] = true;
				else DC->key_state[event.keyboard.keycode] = false;
				break;
			} case ALLEGRO_EVENT_MOUSE_AXES: {
				// 滑鼠給的是「視窗像素」，遊戲裡用的是邏輯座標，所以要反算：
				// 先扣掉留邊，再除以基礎縮放。這正好是畫的時候「乘上縮放、貼到留邊後面」的反運算
				const double mx = (event.mouse.x - Render::offset_x()) / Render::scale();
				const double my = (event.mouse.y - Render::offset_y()) / Render::scale();
				// 滑鼠移到兩側留邊時，夾回畫面內，免得畫出畫布外
				DC->mouse.x = std::max(0.0, std::min(mx, DC->window_width - 1.0));
				DC->mouse.y = std::max(0.0, std::min(my, DC->window_height - 1.0));
				break;
			} case ALLEGRO_EVENT_MOUSE_BUTTON_DOWN: {
				if(event.mouse.button < ALLEGRO_MOUSE_MAX_EXTRA_AXES) {
					DC->mouse_state[event.mouse.button] = true;
					mouse_fresh[event.mouse.button] = true;
				}
				break;
			} case ALLEGRO_EVENT_MOUSE_BUTTON_UP: {
				if(event.mouse.button < ALLEGRO_MOUSE_MAX_EXTRA_AXES) {
					if(mouse_fresh[event.mouse.button]) mouse_release_later[event.mouse.button] = true;
					else DC->mouse_state[event.mouse.button] = false;
				}
				break;
			} default: break;
		}
	}
}

/**
 * @brief Initialize all allegro addons and the game body.
 * @details Only one timer is created since a game and all its data should be processed synchronously.
 */
Game::Game(bool testMode) {
	DataCenter *DC = DataCenter::get_instance();
	GAME_ASSERT(al_init(), "failed to initialize allegro.");

	// initialize allegro addons
	bool addon_init = true;
	addon_init &= al_init_primitives_addon();
	addon_init &= al_init_font_addon();
	addon_init &= al_init_ttf_addon();
	addon_init &= al_init_image_addon();
	addon_init &= al_init_acodec_addon();
	GAME_ASSERT(addon_init, "failed to initialize allegro addons.");

	if(testMode) {
		timer = nullptr;
		event_queue = nullptr;
		display = nullptr;
		debug_log("Game initialized in test mode.\n");
		return;
	}

	// initialize events
	bool event_init = true;
	event_init &= al_install_keyboard();
	event_init &= al_install_mouse();
	event_init &= al_install_audio();
	GAME_ASSERT(event_init, "failed to initialize allegro events.");

	// initialize game body
	GAME_ASSERT(
		timer = al_create_timer(1.0 / DC->FPS),
		"failed to create timer.");
	GAME_ASSERT(
		event_queue = al_create_event_queue(),
		"failed to create event queue.");
	// RESIZABLE：視窗模式下也能拖拉邊框，畫面一樣會等比例縮放
	al_set_new_display_flags(ALLEGRO_WINDOWED | ALLEGRO_RESIZABLE);
	GAME_ASSERT(
		display = al_create_display(DC->window_width, DC->window_height),
		"failed to create display.");

	// backbuffer 一定要在 display 之後建立：這樣它才是放在顯示卡上的「影像 bitmap」，畫起來才快
	// 之後載入的圖片（敵人 PNG）都用線性內插：放大時邊緣是平滑的，不會一格一格
	al_set_new_bitmap_flags(al_get_new_bitmap_flags() | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
	apply_layout(true);

	if(START_FULLSCREEN) toggle_fullscreen();

	debug_log("Game initialized.\n");
	game_init();
}

/**
 * @brief Initialize all auxiliary resources.
 */
void
Game::game_init() {
	SoundCenter *SC = SoundCenter::get_instance();
	ImageCenter *IC = ImageCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	// set window icon
	game_icon = IC->get(game_icon_img_path);
	al_set_display_icon(display, game_icon);

	// register events to event_queue
    al_register_event_source(event_queue, al_get_display_event_source(display));
    al_register_event_source(event_queue, al_get_keyboard_event_source());
    al_register_event_source(event_queue, al_get_mouse_event_source());
    al_register_event_source(event_queue, al_get_timer_event_source(timer));

	// init sound setting
	SC->init();
	Sfx::init();   // 一定要在 SC->init() 之後：音效要接到 SoundCenter 準備好的 mixer 上

	// init font setting
	FC->init();
	apply_layout(true);   // 字型載入之後，才能依縮放載入銳利版



	// game start
	debug_log("Game state: change to START\n");
	state = STATE::START;
	al_start_timer(timer);
}

/**
 * @brief The function processes all data update.
 * @details The behavior of the whole game body is determined by its state.
 * @return Whether the game should keep running (true) or reaches the termination criteria (false).
 * @see Game::STATE
 */
bool
Game::game_update() {
	DataCenter *DC = DataCenter::get_instance();
	OperationCenter *OC = OperationCenter::get_instance();
	SoundCenter *SC = SoundCenter::get_instance();
	++DC->tick;
	world_moving = true;   // 預設世界照常走；只有 LEVEL 狀態會依停格／慢動作改成 false
	// 邊緣偵測的小工具：這一幀「剛按下」key
	auto pressed = [DC](int key) { return DC->key_state[key] && !DC->prev_key_state[key]; };
	if(pressed(ALLEGRO_KEY_F1)) Debug::toggle();   // Debug 模式：任何畫面都可以開關

	switch(state) {
		case STATE::START: {
			// 開遊戲：讀儲存簿（順便讀回已解鎖的顏料）、播選單音樂，然後進主選單
			book.load();
			// 每一關的名稱：只讀關卡檔裡的 TITLE 那一行，給選關畫面用（不用真的載入整關）
			stage_titles.clear();
			for(int n = 1; n <= Level::COUNT; ++n) stage_titles.push_back(read_stage_title(n));
			play_menu_bgm();
			go_menu();
			break;
		} case STATE::MENU: {
			switch(main_menu.update()) {
				case 0:   // Start：從第 1 關開始，先畫一隻新主角
					start_stage = 1;
					canvas.reset();
					debug_log("<Game> state: change to DRAW\n");
					state = STATE::DRAW;
					break;
				case 1:   // Stages：選關
					stage_hero.reset();   // 從主選單直接選關 = 選好關再畫一隻新的
					stage_sel = std::min(book.stages(), Level::COUNT) - 1;   // 一打開就選在「最新玩到的那關」
					debug_log("<Game> state: change to STAGES\n");
					state = STATE::STAGES;
					break;
				case 2:   // Doodle Home：挑一隻去冒險（之後先選關）、放生、跟牠們玩
					open_home(DoodleHome::Mode::BROWSE, STATE::MENU);
					break;
				case 3:
					debug_log("<Game> state: change to ABOUT\n");
					state = STATE::ABOUT;
					break;
				case 4:
					toggle_fullscreen();
					main_menu.set_label(4, fullscreen ? "Fullscreen: ON" : "Fullscreen: OFF");
					break;
				case 5:
					state = STATE::END;
					break;
				default: break;
			}
			break;
		} case STATE::ABOUT: {
			if(pressed(ALLEGRO_KEY_ESCAPE) || pressed(ALLEGRO_KEY_ENTER) ||
			   (DC->mouse_state[1] && !DC->prev_mouse_state[1])) {
				Sfx::play(Sfx::Id::UI_BACK);
				debug_log("<Game> state: change to MENU\n");
				state = STATE::MENU;
			}
			break;
		} case STATE::STAGES: {
			update_stages();
			break;
		} case STATE::HOME: {
			update_home();
			break;
		} case STATE::DRAW: {
			canvas.update();
			if(pressed(ALLEGRO_KEY_ESCAPE)) {
				go_menu();
			} else if(pressed(ALLEGRO_KEY_B)) {
				// 打開塗鴉的家：改挑一隻以前畫的去冒險（從這裡進去，按 Adventure 就直接出發，關卡已經選好了）
				open_home(DoodleHome::Mode::BROWSE, STATE::DRAW);
			} else if(pressed(ALLEGRO_KEY_ENTER) && !canvas.is_empty()) {
				Sfx::play(Sfx::Id::HERO_DONE);   // 「活起來了！」
				// 成品同時交給收藏、儲存簿和 Player：shared_ptr 讓大家一起擁有它
				std::shared_ptr<Doodle> hero = canvas.create_doodle();
				if(book.first_empty() >= 0) {
					keep_in_book(hero);
					begin_run(hero);
				} else {
					// 家裡滿了：先打開家，讓玩家選一隻放生讓新的搬進來（或不收）；不管怎樣，結束後都用新的這隻開始玩
					move_in_hero = hero;
					home.open(book, DoodleHome::Mode::MOVE_IN, hero);
					home_back = STATE::DRAW;
					debug_log("<Game> state: change to HOME (move in)\n");
					state = STATE::HOME;
				}
			}
			break;
		} case STATE::LEVEL: {
			// 停格／慢動作（12/21）：這一幀世界要不要走一步。不走的話主角、鏡頭、敵人、子彈都停住；
			// 但畫線照常（慢動作中還能畫，像「子彈時間」），下面的暫停、過關判斷也照常
			world_moving = Juice::world_step();
			if(world_moving) {
				DC->player->update();
				level.update();   // 鏡頭 + 紅筆批改
			}
			field_drawer.update();
			++DC->level_frames;
			++DC->total_frames;
			if(paint_banner > 0) --paint_banner;
			// 掉進坑：扣 1 血、回到檢查點。血扣光的話，下面的 is_dead() 會接著處理
			if(level.player_fell())
				DC->player->return_to(level.get_checkpoint_x(), level.get_checkpoint_y());
			if(DC->player->is_dead()) {
				// 血歸零：先讓主角播完「被橡皮擦擦掉」的動畫，播完才切到結算畫面。
				// 播的時候不處理過關、暫停、換裝（break），世界照常在動
				if(DC->player->death_finished()) {
					Music::stop();                        // 音樂淡出，讓 Game Over 的音效聽得清楚
					Sfx::play(Sfx::Id::GAME_OVER);
					open_result(false);
					debug_log("<Game> state: change to GAME_OVER\n");
					state = STATE::GAME_OVER;
				}
				break;
			}
			// Debug 模式：作弊、生成、傳送都在 Debug 裡做完；跳關和解鎖要動到 Game 的東西，所以回傳給這裡做
			{
				const Debug::Request req = Debug::update();
				if(req.unlock_all) {
					Paint::set_unlocked(Paint::COUNT - 1);
					book.unlock_stage(Level::COUNT);
					book.save();
				}
				if(req.stage > 0) {
					current_level = req.stage;
					start_level();
					break;
				}
			}
			// F9：錄影／測試用的跳關鍵，當作已經碰到終點（Demo 前可以把這行拿掉）
			const bool skip = pressed(ALLEGRO_KEY_F9);
			if(level.reached_goal() || skip) {
				DC->score += LEVEL_CLEAR_SCORE;
				Sfx::play(Sfx::Id::LEVEL_CLEAR);
				// 過第 n 關解鎖第 n 號顏料（只有第 1～5 關有；Boss 關沒有新顏料）
				if(current_level < Paint::COUNT && current_level > Paint::unlocked()) {
					Paint::set_unlocked(current_level);
					new_paint = current_level;
					paint_banner = PAINT_BANNER_FRAMES;
				}
				// 過第 n 關，選關畫面就可以選第 n+1 關
				book.unlock_stage(std::min(current_level + 1, Level::COUNT));
				book.save();   // 馬上存起來：就算下一關沒玩完就關遊戲，顏料和進度也不會不見
				if(current_level < Level::COUNT) {
					// 先把「舊關卡的畫面」拍下來，再換成新關卡：翻頁時被翻走的就是這張照片
					// backbuffer 裡還留著上一幀畫好的舊關卡，直接複製過去
					ALLEGRO_BITMAP *prev_target = al_get_target_bitmap();
					al_set_target_bitmap(page_snapshot);
					al_draw_bitmap(backbuffer, 0, 0, 0);
					al_set_target_bitmap(prev_target);

					++current_level;
					start_level();
					flip_timer = 0;
					Sfx::play(Sfx::Id::PAGE_FLIP);
					debug_log("<Game> state: change to LEVEL_CLEAR\n");
					state = STATE::LEVEL_CLEAR;
				} else {
					Music::stop();
					Sfx::play(Sfx::Id::GAME_CLEAR);
					open_result(true);
					debug_log("<Game> state: change to GAME_CLEAR\n");
					state = STATE::GAME_CLEAR;
				}
				break;
			}
			// Esc（或原本的 P）：暫停
			if(pressed(ALLEGRO_KEY_ESCAPE) || pressed(ALLEGRO_KEY_P)) {
				Music::set_paused(true);
				Sfx::play(Sfx::Id::UI_OK);
				open_pause();
				debug_log("<Game> state: change to PAUSE\n");
				state = STATE::PAUSE;
				break;
			}
			// 站在換裝站上按 E：打開換裝選單
			if(level.at_station() && pressed(ALLEGRO_KEY_E)) {
				Sfx::play(Sfx::Id::UI_OK);
				wardrobe.open(roster, DC->player->get_doodle());
				debug_log("<Game> state: change to WARDROBE\n");
				state = STATE::WARDROBE;
			}
			break;
		} case STATE::WARDROBE: {
			// 選單只負責「選」，選好了回傳一個動作，真正要做的事在這裡做
			switch(wardrobe.update(roster)) {
				case Wardrobe::Action::NONE:
					break;
				case Wardrobe::Action::CLOSE:
				case Wardrobe::Action::DISCARD: {   // 替換模式按 Esc：新畫的丟掉（take_pending 拿出來不用，就被釋放了）
					std::shared_ptr<Doodle> thrown = wardrobe.take_pending();
					// 丟掉的如果是「等著搬進家」的那隻，也不用搬了：玩家已經說不要牠
					newcomers.erase(std::remove(newcomers.begin(), newcomers.end(), thrown), newcomers.end());
					debug_log("<Game> state: change to LEVEL\n");
					state = STATE::LEVEL;
					break;
				}
				case Wardrobe::Action::FROM_HOME:
					open_home(DoodleHome::Mode::PICK, STATE::WARDROBE);
					break;
				case Wardrobe::Action::WEAR:
					start_swap(roster.at(wardrobe.chosen()));
					break;
				case Wardrobe::Action::DRAW_NEW:
					canvas.reset();
					debug_log("<Game> state: change to REDRAW\n");
					state = STATE::REDRAW;
					break;
				case Wardrobe::Action::REPLACE: {
					std::shared_ptr<Doodle> drawn = wardrobe.take_pending();
					roster.replace(wardrobe.chosen(), drawn);   // 舊的那隻：收藏放手了，Player 也沒在用的話就會被刪掉
					start_swap(drawn);
					break;
				}
			}
			break;
		} case STATE::REDRAW: {
			canvas.update();
			if(pressed(ALLEGRO_KEY_ESCAPE)) {
				wardrobe.open(roster, DC->player->get_doodle());   // 不畫了，回到選單
				debug_log("<Game> state: change to WARDROBE\n");
				state = STATE::WARDROBE;
			} else if(pressed(ALLEGRO_KEY_ENTER) && !canvas.is_empty()) {
				std::shared_ptr<Doodle> drawn = canvas.create_doodle();
				// 換裝站畫的新身體也存進家裡；家裡滿了就先只放在這一局的收藏，等這一局結束再問要不要搬進家
				// （不在關卡中間打開家：會打斷遊戲）
				if(book.first_empty() >= 0) keep_in_book(drawn);
				else                        newcomers.push_back(drawn);
				if(!roster.full()) {
					roster.add(drawn);
					start_swap(drawn);
				} else {
					// 收藏滿了：先不丟掉，回選單讓玩家挑一隻舊的被替換
					wardrobe.open_replace(roster, drawn);
					debug_log("<Game> state: change to WARDROBE (replace)\n");
					state = STATE::WARDROBE;
				}
			}
			break;
		} case STATE::SWAP: {
			// 動畫播到一半：舊的剛好擦完，這一幀真的換身體，後半段畫出來的就是新身體
			if(swap.update())
				DC->player->change_body(swap.take_target());
			if(swap.done()) {
				debug_log("<Game> state: change to LEVEL\n");
				state = STATE::LEVEL;
			}
			break;
		} case STATE::PAUSE: {
			const int choice = pause_menu.update();
			// 音量：選到第 1、2 項時按左右（或點左半邊／右半邊）調整，每次 10%
			if(pause_menu.adjust() != 0 && (pause_menu.selected() == 1 || pause_menu.selected() == 2)) {
				float &v = (pause_menu.selected() == 1) ? DC->music_volume : DC->sfx_volume;
				v = std::max(0.0f, std::min(1.0f, v + 0.1f * pause_menu.adjust()));
				v = std::round(v * 10) / 10;   // 一直加 0.1 會累積誤差（0.1 不能用二進位精確表示），所以每次四捨五入回整數 %
				apply_volume();
				update_pause_labels();
			}
			if(choice == 0 || pressed(ALLEGRO_KEY_ESCAPE) || pressed(ALLEGRO_KEY_P)) {
				Music::set_paused(false);
				debug_log("<Game> state: change to LEVEL\n");
				state = STATE::LEVEL;
			} else if(choice == 3) {
				go_menu();
				play_menu_bgm();
			}
			break;
		} case STATE::GAME_OVER: {
			const int choice = result_menu.update();
			// Retry：從這一關重新開始（保留畫好的主角）。R 鍵也可以
			if(choice == 0 || pressed(ALLEGRO_KEY_R)) {
				start_level();
				debug_log("<Game> state: change to LEVEL\n");
				state = STATE::LEVEL;
			} else if(choice == 1) {
				go_menu();
				play_menu_bgm();
			}
			break;
		} case STATE::LEVEL_CLEAR: {
			// 翻頁的時候世界是停住的：新關卡已經放好了，只是還被舊的那一頁蓋著
			if(++flip_timer >= FLIP_FRAMES) {
				if(paint_banner > 0) Sfx::play(Sfx::Id::UNLOCK);   // 剛解鎖新顏料：新的一頁出現、橫幅跳出來的同時叮一聲
				debug_log("<Game> state: change to LEVEL\n");
				state = STATE::LEVEL;
			}
			break;
		} case STATE::GAME_CLEAR: {
			const int choice = result_menu.update();
			// Play Again：照 proposal，重新畫一隻角色再玩
			if(choice == 0 || pressed(ALLEGRO_KEY_R)) {
				play_menu_bgm();
				if(settle_newcomers(STATE::DRAW)) break;   // 這一局還有沒搬進家的：先搬完再去畫
				start_stage = 1;   // 再玩一次：從第 1 關開始
				canvas.reset();
				debug_log("<Game> state: change to DRAW\n");
				state = STATE::DRAW;
			} else if(choice == 1) {
				go_menu();
				play_menu_bgm();
			}
			break;
		} case STATE::END: {
			return false;
		}
	}
	// 音效、音樂：不管什麼狀態每幀都要走（暫停中也要讓畫線的沙沙聲淡掉）
	Sfx::update();
	Music::update();
	Juice::update();   // 震動變弱、拉近彈回：用真實時間，停格中也照樣走
	// If the game is not paused, we should progress update.
	if(state != STATE::PAUSE) {
		SC->update();
		// 只有「正在玩」的狀態，世界才會動；選單、翻頁、結算、換裝中，敵人和子彈都停住
		const bool playing = (state == STATE::LEVEL);
		if(playing && world_moving) {
			OC->update();
		}
	}
	// game_update is finished. The states of current frame will be previous states of the next frame.
	memcpy(DC->prev_key_state, DC->key_state, sizeof(DC->key_state));
	memcpy(DC->prev_mouse_state, DC->mouse_state, sizeof(DC->mouse_state));
	return true;
}


/**
 * @brief Draw the whole game and objects.
 */
void
Game::game_draw() {
	DataCenter *DC = DataCenter::get_instance();
	OperationCenter *OC = OperationCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();

	// 視窗大小變了（切全螢幕、拖拉邊框）就重算；沒變什麼都不做
	apply_layout();
	// 之後所有東西都畫在 backbuffer 上。座標一樣是邏輯座標，Render::screen() 會乘上基礎縮放
	al_set_target_bitmap(backbuffer);
	Render::screen();

	// Flush the screen first.
	al_clear_to_color(al_map_rgb(250, 248, 240));

	// 關卡畫面（LEVEL / PAUSE / GAME_OVER 都要畫出底下的世界）
	if(state == STATE::LEVEL || state == STATE::PAUSE || state == STATE::GAME_OVER ||
	   state == STATE::LEVEL_CLEAR || state == STATE::GAME_CLEAR ||
	   state == STATE::WARDROBE || state == STATE::SWAP) {
		// 1. 世界座標：整個畫面往左平移 camera_x、往上平移 camera_y，之後畫的東西都會自動跟著捲動
		ALLEGRO_TRANSFORM camera;
		al_identity_transform(&camera);
		al_translate_transform(&camera, -DC->camera_x, -DC->camera_y);
		al_scale_transform(&camera, DC->zoom, DC->zoom);   // 再縮放（12/16）：先平移再縮，縮放的中心才是畫面左上角
		Juice::apply(camera);  // 打擊感（12/21）：拉近、震動，只改「怎麼看」
		Render::use(camera);   // 鏡頭平移 × 鏡頭縮放 × 基礎縮放

		level.draw_background();
		level.draw_map();
		level.draw_goal();
		OC->draw();
		if(state == STATE::SWAP) swap.draw();   // 換裝中：主角由換裝動畫來畫（擦掉、畫出來）
		else                     DC->player->draw();
		field_drawer.draw();
		if(state == STATE::LEVEL) level.draw_station_prompt();   // 「Press E」只在能按的時候出現
		Debug::draw_world();   // 碰撞框、格線（Debug 模式關著就什麼都不畫）

		// 2. 螢幕座標：恢復成不平移，HUD 和遮罩才會固定在畫面上
		Render::screen();

		// 換裝選單打開時不畫 HUD：開場的「Your doodle is ...」會跟選單的字疊在一起
		if(state != STATE::WARDROBE) {
			DC->player->draw_hud();
			draw_score();
		}
		level.draw_title();
		level.draw_victory();   // Boss 打倒後蓋上「100 分」的印章（12/21）
		Debug::draw_screen();
	}

	switch(state) {
		case STATE::MENU: {
			draw_title_screen();
			main_menu.draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(40, 40, 40));
			break;
		} case STATE::ABOUT: {
			draw_about();
			break;
		} case STATE::STAGES: {
			draw_stages();
			break;
		} case STATE::HOME: {
			home.draw();
			break;
		} case STATE::DRAW: {
			// 先蓋一張白紙，把後面的背景遮住
			al_draw_filled_rectangle(0, 0, DC->window_width, DC->window_height, al_map_rgb(250, 248, 240));
			canvas.draw();
			Sketch::text(FC->courier_new[FontSize::MEDIUM], al_map_rgb(120, 120, 120),
				DC->window_width / 2., DC->window_height - 75, ALLEGRO_ALIGN_CENTRE, "ESC: main menu");
			if(start_stage > 1) {   // 從選關進來的：提醒一下等一下從第幾關開始
				char buf[32];
				std::snprintf(buf, sizeof(buf), "Start: Stage %d", start_stage);
				Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(40, 40, 40), 20, 60, ALLEGRO_ALIGN_LEFT, buf);
			}
			break;
		} case STATE::WARDROBE: {
			wardrobe.draw(roster, DC->player->get_doodle());
			break;
		} case STATE::REDRAW: {
			// 跟開局畫角色同一張畫布；上面多一行說明
			al_draw_filled_rectangle(0, 0, DC->window_width, DC->window_height, al_map_rgb(250, 248, 240));
			canvas.draw();
			Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(40, 40, 40),
				DC->window_width / 2., 60, ALLEGRO_ALIGN_CENTRE, "Draw a new body!");
			Sketch::text(FC->courier_new[FontSize::MEDIUM], al_map_rgb(120, 120, 120),
				DC->window_width / 2., 100, ALLEGRO_ALIGN_CENTRE, "ESC: back to the wardrobe");
			break;
		} case STATE::SWAP: {
			break;
		} case STATE::START: {
			break;
		} case STATE::LEVEL: {
			break;
		} case STATE::PAUSE: {
			al_draw_filled_rectangle(0, 0, DC->window_width, DC->window_height, al_map_rgba(30, 30, 30, 150));
			Sketch::text(FC->caviar_dreams[FontSize::LARGE], al_map_rgb(255, 255, 255),
				DC->window_width / 2., 150, ALLEGRO_ALIGN_CENTRE, "GAME PAUSED");
			pause_menu.draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(255, 255, 255));
			Sketch::text(FC->courier_new[FontSize::SMALL], al_map_rgb(220, 220, 220),
				DC->window_width / 2., 500, ALLEGRO_ALIGN_CENTRE, "W/S: choose   A/D: volume   ENTER: select   ESC: back to game");
			break;
		} case STATE::GAME_OVER: {
			draw_result("GAME OVER", false);
			break;
		} case STATE::LEVEL_CLEAR: {
			draw_page_flip();
			break;
		} case STATE::GAME_CLEAR: {
			draw_result("ALL CLEAR!", true);
			break;
		} case STATE::END: {
			break;
		}
	}

	// 新顏料解鎖的通知：翻頁時和下一關開頭幾秒，最後 1 秒淡出
	if(paint_banner > 0 && (state == STATE::LEVEL || state == STATE::LEVEL_CLEAR)) {
		const float a = std::min(1.0f, paint_banner / 60.0f);
		const float cx = DC->window_width / 2.0f, y = 250;
		al_draw_filled_rounded_rectangle(cx - 230, y - 20, cx + 230, y + 62, 10, 10, al_map_rgba_f(0.98f * a, 0.97f * a, 0.94f * a, a));
		al_draw_filled_circle(cx - 190, y + 21, 18, Paint::color(new_paint, a));
		char text[64];
		std::snprintf(text, sizeof(text), "New paint: %s!", Paint::name(new_paint));
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgba_f(0.16f * a, 0.16f * a, 0.16f * a, a),
			cx + 10, y - 8, ALLEGRO_ALIGN_CENTRE, text);
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgba_f(0.35f * a, 0.35f * a, 0.35f * a, a),
			cx + 10, y + 28, ALLEGRO_ALIGN_CENTRE, "Use it the next time you draw a body");
	}
	present();
}


/**
 * 翻頁：舊關卡的截圖像書頁一樣，以左邊為軸往左翻走，露出底下的新關卡。
 * 做法：把截圖的寬度從 800 慢慢壓扁到 0（左邊固定），再在頁緣畫一道陰影，看起來就像頁面立起來翻過去。
 */
void
Game::draw_page_flip() {
	DataCenter *DC = DataCenter::get_instance();
	const double W = DC->window_width, H = DC->window_height;
	const double t = static_cast<double>(flip_timer) / FLIP_FRAMES;   // 0 → 1
	const double e = t * t * (3 - 2 * t);   // smoothstep：慢 → 快 → 慢，比等速自然
	const double page_w = W * (1 - e);
	if(page_w < 1) return;

	// 1. 頁緣陰影：落在新關卡上，越靠近頁緣越深
	for(int i = 0; i < 24; ++i) {
		const float a = 0.25f * (1 - i / 24.0f) * (1 - e);
		al_draw_line(page_w + i, 0, page_w + i, H, al_map_rgba_f(0, 0, 0, a), 1);
	}
	// 2. 被翻走的那一頁：翻得越多越暗（頁面轉向側面，照到的光變少）
	const float light = 1 - 0.35f * e;
	// 截圖是「像素」大小，畫到邏輯座標的 W×H（基礎縮放會再把它放回像素大小）
	al_draw_tinted_scaled_bitmap(page_snapshot, al_map_rgb_f(light, light, light),
		0, 0, Render::pixel_w(), Render::pixel_h(), 0, 0, page_w, H, 0);
	// 3. 頁緣：一條鉛筆線
	al_draw_line(page_w, 0, page_w, H, al_map_rgb(120, 118, 110), 2);
}

/**
 * 把 800×600 的 backbuffer 等比例放大，置中貼到視窗上。
 * 等比例：取「寬能放大幾倍」和「高能放大幾倍」裡比較小的那個，畫面才不會被拉長或壓扁；
 * 另一個方向多出來的空間，左右（或上下）平分當作留邊。
 */
void
Game::present() {
	al_set_target_backbuffer(display);
	ALLEGRO_TRANSFORM identity;
	al_identity_transform(&identity);
	al_use_transform(&identity);   // 視窗本身用像素座標
	al_clear_to_color(al_map_rgb(225, 222, 212));   // 留邊：比紙再深一點的顏色，看得出畫面的邊界
	al_draw_bitmap(backbuffer, Render::offset_x(), Render::offset_y(), 0);   // 1:1 貼上去，不放大，所以不會糊
	al_flip_display();
}

void
Game::apply_layout(bool force) {
	if(!display) return;   // 測試模式沒有視窗
	const bool changed = Render::layout(al_get_display_width(display), al_get_display_height(display));
	if(!changed && !force && backbuffer) return;
	// backbuffer 和翻頁截圖：跟螢幕一樣多像素（RGB 和以前一樣是畫在顯示卡上的 bitmap）
	if(backbuffer) al_destroy_bitmap(backbuffer);
	if(page_snapshot) al_destroy_bitmap(page_snapshot);
	GAME_ASSERT(backbuffer = al_create_bitmap(Render::pixel_w(), Render::pixel_h()), "failed to create backbuffer.");
	GAME_ASSERT(page_snapshot = al_create_bitmap(Render::pixel_w(), Render::pixel_h()), "failed to create page snapshot.");
	// 字：縮放變了就重新載入一份對應大小的銳利字型
	FontCenter::get_instance()->rebuild_sharp(Render::scale());
	// 鏡頭：視野變寬了，鏡頭位置要重新夾在世界範圍內（不然換到全螢幕的那一幀會看到世界外面）
	level.snap_camera();
	// 選單：畫面中間移到哪，選單就跟到哪
	const float cx = DataCenter::get_instance()->window_width / 2.0f;
	main_menu.recenter(cx);
	pause_menu.recenter(cx);
	result_menu.recenter(cx);
}

/**
 * game_update 剛跑完：這一輪按下的鍵都已經被看過了。
 * 「按下又馬上放開」的鍵現在才真的放開；下一次 update 看到 prev=true、now=false，跟正常放開一樣。
 */
void
Game::settle_input() {
	DataCenter *DC = DataCenter::get_instance();
	for(int k = 0; k < ALLEGRO_KEY_MAX; ++k) {
		if(key_release_later[k]) DC->key_state[k] = false;
		key_fresh[k] = key_release_later[k] = false;
	}
	for(int b = 0; b < ALLEGRO_MOUSE_MAX_EXTRA_AXES; ++b) {
		if(mouse_release_later[b]) DC->mouse_state[b] = false;
		mouse_fresh[b] = mouse_release_later[b] = false;
	}
}

/**
 * 視窗 ⇄ 全螢幕。用 FULLSCREEN_WINDOW（無邊框、蓋滿螢幕的視窗），
 * 不用真正的 FULLSCREEN：不會改螢幕解析度，切換快、按 Alt+Tab 也不會黑屏。
 */
void
Game::toggle_fullscreen() {
	fullscreen = !fullscreen;
	al_set_display_flag(display, ALLEGRO_FULLSCREEN_WINDOW, fullscreen);
}
/**
 * 開始播換裝動畫。身體不是現在換，是動畫播到一半（舊的擦完）時才換，見 STATE::SWAP。
 */
void
Game::start_swap(std::shared_ptr<Doodle> target) {
	level.use_station();   // 只能用一次的換裝站（Boss 房）：真的換了才算用掉，打開選單又關掉不算
	swap.start(std::move(target));
	debug_log("<Game> state: change to SWAP\n");
	state = STATE::SWAP;
}

/**
 * 開始（或重新開始）一關：清空場上、主角回到出生點、關卡放好敵人和鏡頭。
 */
void
Game::start_level() {
	DataCenter *DC = DataCenter::get_instance();
	OperationCenter *OC = OperationCenter::get_instance();
	OC->clear_level();
	Juice::reset();   // 上一關還在震、還在慢動作的話，不要帶進新的一關
	// 每次開始（包括 GAME_OVER 按 R 重來）都重新讀一次關卡檔：
	// 改完 stageN.txt 存檔，在遊戲裡死掉按 R，就能直接看到新的關卡，不用重開遊戲
	level.load(current_level);
	DC->level_frames = 0;
	DC->player->respawn();
	field_drawer.reset();
	level.start();
	// 這一關的音樂（要在 start() 之後：放好敵人才知道是不是 Boss 房）。
	// 跟上一關同一首就不會換（Music::play 會略過），重來（Retry）時接著播
	Music::play(Music::for_stage(current_level, level.is_boss_fight()));
}

Game::~Game() {
	Sfx::shutdown();     // 音效、音樂要在音效系統關掉之前先釋放
	Music::shutdown();
	DataCenter::get_instance()->player.reset();   // 先釋放主角（連同它的 bitmap），再關掉 display
	if(page_snapshot) al_destroy_bitmap(page_snapshot);
	if(backbuffer) al_destroy_bitmap(backbuffer);   // bitmap 屬於 display，要在 display 之前釋放
	if(display) al_destroy_display(display);
	if(timer) al_destroy_timer(timer);
	if(event_queue) al_destroy_event_queue(event_queue);
}

// ======================== 選單、音樂、儲存簿（第 6 步） ========================

namespace {
	// 幀數 → 「分:秒」
	std::string format_time(int frames) {
		const int sec = frames / 60;
		char buf[16];
		std::snprintf(buf, sizeof(buf), "%02d:%02d", sec / 60, sec % 60);
		return buf;
	}

	// 從關卡檔讀出 TITLE 那一行（例如「Level 2 - Geometry Tower」→ 只留「Geometry Tower」）
	std::string read_stage_title(int n) {
		std::ifstream in("./assets/level/stage" + std::to_string(n) + ".txt");
		std::string line;
		while(std::getline(in, line)) {
			if(line.rfind("TITLE", 0) != 0) continue;   // rfind(..., 0) == 0：這一行是不是以 TITLE 開頭
			std::string t = line.substr(5);
			const size_t dash = t.find(" - ");          // 去掉前面的「Level N - 」，卡片上已經有關卡編號了
			if(dash != std::string::npos) t = t.substr(dash + 3);
			while(!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(t.begin());
			while(!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
			return t;
		}
		return "";
	}

	// 儲存簿的 6 格：3 欄 × 2 列
	constexpr float SLOT_W = 210, SLOT_H = 160, SLOT_GAP_X = 240, SLOT_GAP_Y = 185, SLOT_TOP = 115;
	// 卡片以畫面中間為準排開（全螢幕時畫面比較寬，中間就不是 400 了）
	float slot_x(int i) { return DataCenter::get_instance()->window_width / 2.0f + (i % 3 - 1) * SLOT_GAP_X - SLOT_W / 2; }
	float slot_y(int i) { return SLOT_TOP + (i / 3) * SLOT_GAP_Y; }
}

void
Game::play_menu_bgm() {
	Music::set_paused(false);   // 從暫停選單回主選單：先解除暫停，不然選單音樂也不會動
	Music::play(Music::Track::MENU);
	apply_volume();
}

void
Game::play_level_bgm() {
	Music::set_paused(false);
	// 新的一局：這一關的音樂從頭播（current_level 這時還是上一局的，所以用 start_stage）
	Music::restart(Music::for_stage(start_stage, start_stage == Level::COUNT));
	apply_volume();
}

void
Game::apply_volume() {
	DataCenter *DC = DataCenter::get_instance();
	// 音樂音量不用在這裡設：Music::update() 每幀都會讀 DC->music_volume
	SoundCenter::get_instance()->set_default_gain(DC->sfx_volume);   // 之後播的音效都用這個音量（Sfx 也是每次播都讀）
}

void
Game::go_menu() {
	OperationCenter::get_instance()->clear_level();   // 場上的敵人、子彈都清掉：回到選單就不是「這一局」了
	if(settle_newcomers(STATE::MENU)) return;         // 這一局換裝站畫的還沒搬進家：先打開家處理，處理完會再回來這裡
	main_menu.set({ "Start", "Stages", "Doodle Home", "About", fullscreen ? "Fullscreen: ON" : "Fullscreen: OFF", "Exit" }, DataCenter::get_instance()->window_width / 2.0f, 235);
	debug_log("<Game> state: change to MENU\n");
	state = STATE::MENU;
}

void
Game::open_pause() {
	pause_menu.set({ "Continue", "", "", "Main Menu" }, DataCenter::get_instance()->window_width / 2.0f, 250, 56);
	pause_menu.set_adjustable(1);
	pause_menu.set_adjustable(2);
	update_pause_labels();
}

void
Game::update_pause_labels() {
	DataCenter *DC = DataCenter::get_instance();
	char buf[48];
	std::snprintf(buf, sizeof(buf), "Music   <  %3d%%  >", static_cast<int>(std::lround(DC->music_volume * 100)));
	pause_menu.set_label(1, buf);
	std::snprintf(buf, sizeof(buf), "Sound FX   <  %3d%%  >", static_cast<int>(std::lround(DC->sfx_volume * 100)));
	pause_menu.set_label(2, buf);
}

void
Game::open_result(bool victory) {
	result_menu.set({ victory ? "Play Again" : "Retry", "Main Menu" }, DataCenter::get_instance()->window_width / 2.0f, 410);
}

void
Game::begin_run(std::shared_ptr<Doodle> hero) {
	DataCenter *DC = DataCenter::get_instance();
	roster.clear();          // 新的一局：收藏從這一隻開始
	roster.add(hero);        // 第 0 隻 = 主角，之後不能被替換
	DC->player = std::make_unique<Player>(hero);
	DC->score = 0;
	DC->total_frames = 0;
	paint_banner = 0;
	play_level_bgm();
	current_level = start_stage;
	start_level();
	debug_log("<Game> state: change to LEVEL\n");
	state = STATE::LEVEL;
}

void
Game::draw_title_screen() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float cx = DC->window_width / 2.0f;
	Sketch::text(FC->caviar_dreams[FontSize::LARGE], al_map_rgb(40, 40, 40), cx, 90, ALLEGRO_ALIGN_CENTRE, "My Doodle Is Alive");
	// 標題底下：一條用已解鎖顏料畫的彩色底線（越玩越多色）
	for(int i = 0; i <= Paint::unlocked(); ++i) {
		const float seg = 300.0f / (Paint::unlocked() + 1);
		al_draw_line(cx - 150 + i * seg, 145, cx - 150 + (i + 1) * seg, 145, Paint::color(i), 5);
	}
	// 儲存簿裡的角色在畫面下方排成一排，上下輕輕跳動，像在等你挑
	int k = 0;
	for(int i = 0; i < SaveBook::SLOTS; ++i) {
		if(book.empty(i)) continue;
		ALLEGRO_BITMAP *bmp = book.at(i)->get_bitmap(Doodle::boil_frame(DC->tick));
		const float w = book.at(i)->get_width(), h = book.at(i)->get_height();   // 邏輯大小（圖片本身是 BAKE 倍大）
		const float x = 120 + k * 112, bob = std::sin((DC->tick + k * 20) * 0.06f) * 4;
		al_draw_scaled_bitmap(bmp, 0, 0, w * Doodle::BAKE, h * Doodle::BAKE, x - w * 0.35f, 590 - h * 0.7f + bob, w * 0.7f, h * 0.7f, 0);
		++k;
	}
	Sketch::text(FC->courier_new[FontSize::SMALL], al_map_rgb(120, 120, 120), cx, 520, ALLEGRO_ALIGN_CENTRE,
		"W/S: choose   ENTER: select   F11: fullscreen");
}

void
Game::draw_about() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float cx = DC->window_width / 2.0f;
	const ALLEGRO_COLOR ink = al_map_rgb(40, 40, 40);
	Sketch::text(FC->caviar_dreams[FontSize::LARGE], ink, cx, 50, ALLEGRO_ALIGN_CENTRE, "How to Play");
	const char *lines[] = {
		"Draw your hero, then press ENTER - it comes alive!",
		"A / D : move    W : jump    S : drop down",
		"Right click : shoot charcoal",
		"Left click : draw a platform, wall, ball or spring",
		"E : change body at an eraser station",
		"Clear a stage to unlock a new paint color",
		"Beat the Red Pen Teacher in stage 6!",
		"ESC : pause        F11 : fullscreen",
	};
	float y = 140;
	for(const char *l : lines) {
		Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], ink, cx, y, ALLEGRO_ALIGN_CENTRE, l);
		y += 46;
	}
	Sketch::text(FC->courier_new[FontSize::MEDIUM], al_map_rgb(120, 120, 120), cx, 540, ALLEGRO_ALIGN_CENTRE, "ESC / ENTER: back");
}

void
Game::draw_result(const char *title, bool victory) {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float cx = DC->window_width / 2.0f;
	const ALLEGRO_COLOR white = al_map_rgb(255, 255, 255);
	al_draw_filled_rectangle(0, 0, DC->window_width, DC->window_height, al_map_rgba(0, 0, 0, 150));
	// 文字後面再墊一塊更暗的板子：關卡裡的提示文字（例如 Boss 房正中間那兩行）才不會跟結算的字疊在一起
	al_draw_filled_rounded_rectangle(cx - 270, 95, cx + 270, 490, 18, 18, al_map_rgba(0, 0, 0, 200));
	Sketch::text(FC->caviar_dreams[FontSize::LARGE], white, cx, 130, ALLEGRO_ALIGN_CENTRE, title);
	char buf[96];
	std::snprintf(buf, sizeof(buf), "Score: %d", DC->score);
	Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], white, cx, 220, ALLEGRO_ALIGN_CENTRE, buf);
	// 輸了看「這一關花了多久」，贏了看「整局花了多久」
	std::snprintf(buf, sizeof(buf), victory ? "Total time: %s" : "Time on this stage: %s",
		format_time(victory ? DC->total_frames : DC->level_frames).c_str());
	Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], white, cx, 265, ALLEGRO_ALIGN_CENTRE, buf);
	if(victory) {
		std::snprintf(buf, sizeof(buf), "Paints unlocked: %d / %d", Paint::unlocked(), Paint::COUNT - 1);
		Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], white, cx, 310, ALLEGRO_ALIGN_CENTRE, buf);
	}
	result_menu.draw(FC->caviar_dreams[FontSize::MEDIUM], white);
}

void
Game::draw_score() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	char buf[64];
	// 放在左上角血量的下面：右上角有關卡名稱，考卷關的卷頭也在上面，放右邊會疊到
	std::snprintf(buf, sizeof(buf), "Score %d    %s", DC->score, format_time(DC->level_frames).c_str());
	Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgb(60, 60, 60), 20, 72, ALLEGRO_ALIGN_LEFT, buf);
}

void
Game::open_home(DoodleHome::Mode mode, STATE back) {
	home.open(book, mode);
	home_back = back;
	debug_log("<Game> state: change to HOME\n");
	state = STATE::HOME;
}

/**
 * 塗鴉的家回傳的 Action 在這裡處理：家只負責「選」，改存檔、開始一局、換身體都是 Game 的事
 * （跟換裝選單 Wardrobe 同一個分工）。
 */
void
Game::update_home() {
	DataCenter *DC = DataCenter::get_instance();
	switch(home.update()) {
		case DoodleHome::Action::NONE:
			break;
		case DoodleHome::Action::BACK:
			if(home_back == STATE::WARDROBE) {          // 換裝站進來的：回換裝選單
				wardrobe.open(roster, DC->player->get_doodle());
				state = STATE::WARDROBE;
			} else if(home_back == STATE::MENU) {
				go_menu();
			} else {
				state = home_back;                       // 畫圖畫面
			}
			break;
		case DoodleHome::Action::ADVENTURE:
			if(home_back == STATE::DRAW) {
				begin_run(home.result_doodle());         // 從畫圖畫面進來：關卡已經決定好了（start_stage），直接出發
			} else {
				// 從主選單進來：先去選關，選好就用這隻出發（不用再畫）
				stage_hero = home.result_doodle();
				stage_sel = std::min(book.stages(), Level::COUNT) - 1;
				debug_log("<Game> state: change to STAGES (with a doodle from home)\n");
				state = STATE::STAGES;
			}
			break;
		case DoodleHome::Action::PICK:
			take_from_home(home.result_doodle());
			break;
		case DoodleHome::Action::RELEASED:
			// 走出門了：從存檔刪掉那一格。家還開著，可以繼續玩
			book.erase(home.result_slot());
			book.save();
			break;
		case DoodleHome::Action::MOVED_IN:
			// 舊的走了、新的搬進那一格（放進去會蓋掉舊的，所以不用另外 erase）
			book.put(home.result_slot(), home.result_doodle());
			book.save();
			after_moving();
			break;
		case DoodleHome::Action::REJECT:
			after_moving();
			break;
	}
}

void
Game::after_moving() {
	// 1. 開局畫的那隻：不管有沒有搬進家，都用牠開始這一局
	if(move_in_hero) {
		std::shared_ptr<Doodle> hero = std::move(move_in_hero);   // move 之後 move_in_hero 就空了，下次不會誤用
		begin_run(hero);
		return;
	}
	// 2. 一局結束時的搬家：還有下一隻就繼續，沒有就去原本要去的地方
	if(settle_newcomers(after_move_in)) return;
	if(after_move_in == STATE::DRAW) {
		start_stage = 1;
		canvas.reset();
		debug_log("<Game> state: change to DRAW\n");
		state = STATE::DRAW;
	} else {
		go_menu();
	}
}

bool
Game::settle_newcomers(STATE next) {
	// 家裡有空格的話直接住進去，不用問（例如這一局中間玩家去家裡放生過）
	while(!newcomers.empty() && book.first_empty() >= 0) {
		keep_in_book(newcomers.front());
		newcomers.erase(newcomers.begin());
	}
	if(newcomers.empty()) return false;
	// 還是放不下：一次處理一隻，處理完 after_moving() 會再呼叫這裡處理下一隻
	after_move_in = next;
	home.open(book, DoodleHome::Mode::MOVE_IN, newcomers.front());
	newcomers.erase(newcomers.begin());
	home_back = next;
	debug_log("<Game> state: change to HOME (move in after the run)\n");
	state = STATE::HOME;
	return true;
}

void
Game::take_from_home(std::shared_ptr<Doodle> d) {
	DataCenter *DC = DataCenter::get_instance();
	// 1. 已經在這一局的收藏裡（例如開局的主角）：直接穿上；正穿著就什麼都不用做
	const int idx = roster.index_of(d.get());
	if(idx >= 0) {
		if(d.get() == DC->player->get_doodle()) state = STATE::LEVEL;
		else                                    start_swap(roster.at(idx));
		return;
	}
	// 2. 收藏還有位子：加進去並換上
	if(!roster.full()) {
		roster.add(d);
		start_swap(d);
		return;
	}
	// 3. 收藏滿了：跟換裝站畫新的一樣，回換裝選單選一隻被替換
	wardrobe.open_replace(roster, d);
	debug_log("<Game> state: change to WARDROBE (replace)\n");
	state = STATE::WARDROBE;
}

void
Game::keep_in_book(std::shared_ptr<Doodle> d) {
	book.auto_add(d);
	book.save();
}

void
Game::update_stages() {
	DataCenter *DC = DataCenter::get_instance();
	auto pressed = [DC](int key) { return DC->key_state[key] && !DC->prev_key_state[key]; };
	const int n = Level::COUNT;
	const int before = stage_sel;   // 記住移動前選哪一格：有變才「喀」一聲（到邊邊按不動就不響）
	// 跟儲存簿同樣的 3 欄 × 2 列；鎖住的關也可以選到（才看得到要解鎖幾關），只是按 Enter 沒反應
	if(pressed(ALLEGRO_KEY_LEFT)  || pressed(ALLEGRO_KEY_A)) stage_sel = std::max(0, stage_sel - 1);
	if(pressed(ALLEGRO_KEY_RIGHT) || pressed(ALLEGRO_KEY_D)) stage_sel = std::min(n - 1, stage_sel + 1);
	if(pressed(ALLEGRO_KEY_UP)    || pressed(ALLEGRO_KEY_W)) stage_sel = (stage_sel >= 3) ? stage_sel - 3 : stage_sel;
	if(pressed(ALLEGRO_KEY_DOWN)  || pressed(ALLEGRO_KEY_S)) stage_sel = (stage_sel + 3 < n) ? stage_sel + 3 : stage_sel;

	bool confirm = pressed(ALLEGRO_KEY_ENTER) || pressed(ALLEGRO_KEY_SPACE);
	if(DC->mouse_state[1] && !DC->prev_mouse_state[1]) {
		for(int i = 0; i < n; ++i) {
			const double mx = DC->mouse.x, my = DC->mouse.y;
			if(mx > slot_x(i) && mx < slot_x(i) + SLOT_W && my > slot_y(i) && my < slot_y(i) + SLOT_H) {
				stage_sel = i;
				confirm = true;
			}
		}
	}
	if(stage_sel != before) Sfx::play(Sfx::Id::UI_MOVE);
	if(pressed(ALLEGRO_KEY_ESCAPE)) {
		Sfx::play(Sfx::Id::UI_BACK);
		stage_hero.reset();
		debug_log("<Game> state: change to MENU\n");
		state = STATE::MENU;
		return;
	}
	// stage_sel 從 0 開始、關卡從 1 開始：第 stage_sel+1 關，要 <= 玩到的那一關才能選
	if(confirm && stage_sel + 1 > book.stages()) Sfx::play(Sfx::Id::UI_DENY);   // 還沒解鎖：「叭」
	if(confirm && stage_sel + 1 <= book.stages()) {
		Sfx::play(Sfx::Id::UI_OK);
		start_stage = stage_sel + 1;
		if(stage_hero) {   // 從家裡挑好的：直接出發
			std::shared_ptr<Doodle> hero = std::move(stage_hero);
			begin_run(hero);
			return;
		}
		canvas.reset();
		debug_log("<Game> state: change to DRAW\n");
		state = STATE::DRAW;
	}
}

void
Game::draw_stages() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const float cx = DC->window_width / 2.0f;
	const ALLEGRO_COLOR ink = al_map_rgb(40, 40, 40), gray = al_map_rgb(170, 170, 170);
	Sketch::text(FC->caviar_dreams[FontSize::LARGE], ink, cx, 30, ALLEGRO_ALIGN_CENTRE, "Select Stage");

	for(int i = 0; i < Level::COUNT; ++i) {
		const float x = slot_x(i), y = slot_y(i), mid = x + SLOT_W / 2;
		const bool open = (i + 1 <= book.stages());
		const bool boss = (i + 1 == Level::COUNT);
		Sketch::rect(x, y, SLOT_W, SLOT_H);
		if(i == stage_sel) Sketch::rect(x - 5, y - 5, SLOT_W + 10, SLOT_H + 10);
		char num[16];
		std::snprintf(num, sizeof(num), "%d", i + 1);
		// 大大的關卡編號；Boss 關用紅筆的顏色
		const ALLEGRO_COLOR num_color = !open ? gray : boss ? al_map_rgb(200, 40, 40) : ink;
		Sketch::text(FC->caviar_dreams[FontSize::LARGE], num_color, mid, y + 22, ALLEGRO_ALIGN_CENTRE, num);
		const std::string &title = (i < static_cast<int>(stage_titles.size())) ? stage_titles[i] : std::string();
		Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], open ? ink : gray, mid, y + 92, ALLEGRO_ALIGN_CENTRE,
			open ? title.c_str() : "LOCKED");
	}
	const char *help = (stage_sel + 1 > book.stages()) ? "Clear the stage before it to unlock    ESC: back"
		: stage_hero ? "ENTER: go on an adventure here    ESC: back"
		: "ENTER: draw your hero and start here    ESC: back";
	// 從家裡挑好的那隻：在左上角跟著，提醒「等一下是牠出發」
	if(stage_hero) {
		const float w = stage_hero->get_width(), h = stage_hero->get_height(), s = 0.7f;
		al_draw_scaled_bitmap(stage_hero->get_bitmap(Doodle::boil_frame(DC->tick)), 0, 0, w * Doodle::BAKE, h * Doodle::BAKE,
			30, 95 - h * s, w * s, h * s, 0);
	}
	Sketch::text(FC->courier_new[FontSize::MEDIUM], al_map_rgb(90, 90, 90), cx, 500, ALLEGRO_ALIGN_CENTRE, help);
}
