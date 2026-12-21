#ifndef DATACENTER_H_INCLUDED
#define DATACENTER_H_INCLUDED

#include <map>
#include <memory>
#include <vector>
#include <allegro5/keycodes.h>
#include <allegro5/mouse.h>
#include "../shapes/Point.h"
#include "../projectile/InkBullet.h"
#include "../player/Player.h"
#include "../enemy/Enemy.h"
#include "../drawn/DrawnObject.h"
#include "../terrain/Terrain.h"
#include "../item/Item.h"


/**
 * @brief Stores generic global data and relatively small data structures.
 * @details The globally used data such as FPS (frames per second), windows size, game region, and states of input devices (mouse and keyboard).
 * Player and Level are stored here mainly because the objects are small enough that do not require complex management.
 * Other specific data like game objects (towers, monsters ... etc) or ALLEGRO_BITMAP will be managed by other center objects.
 */
class DataCenter
{
public:
	static DataCenter *get_instance() {
		static DataCenter DC;
		return &DC;
	}
	~DataCenter();
public:
	double FPS;
	int window_width, window_height;
	/**
	 * @brief The width and height of game area (not window size). That is, the region excludes menu region.
	 * @details The game area is sticked to the top-left of the display window.
	 */
	int game_field_length;
	/**
	 * @brief Stores the keyboard state whether a key is being pressed.
	 * @details The states will be updated once a key is pressed, asynchronously with frame update.
	 * @see Game::execute()
	 */
	bool key_state[ALLEGRO_KEY_MAX];
	/**
	 * @brief Stores the keyboard states of the previous frame.
	 * @details The states will be updated every frame.
	 * @see Game::game_update()
	 */
	bool prev_key_state[ALLEGRO_KEY_MAX];
	/**
	 * @brief Stores the mouse position relative to the game window.
	 * @details The state will be update once the mouse is moved.
	 * @see Game::execute()
	 */
	Point mouse;
	/**
	 * @brief Stores the state of every mouse button.
	 * @details The state will be update once a mouse button is clicked.
	 * @see Game::execute()
	 */
	bool mouse_state[ALLEGRO_MOUSE_MAX_EXTRA_AXES];
	/**
	 * @brief Stores the state of every mouse button of the previous frame.
	 * @details The state will be update every frame.
	 * @see Game::game_update()
	 */
	bool prev_mouse_state[ALLEGRO_MOUSE_MAX_EXTRA_AXES];
public:
	// 場上所有的墨水彈。放在 DataCenter，之後 OperationCenter 才能拿它們跟敵人做碰撞判定
	std::vector<std::unique_ptr<InkBullet>> ink_bullets;
	// 場上所有的敵人。存的型別是父類別 Enemy，所以各種敵人都能放進同一個清單
	std::vector<std::unique_ptr<Enemy>> enemies;
	// 玩家在關卡中畫出來的東西（平台、牆、球、彈簧），最多 5 個
	std::vector<std::unique_ptr<DrawnObject>> drawn;
	// 關卡地形（地面、方塊、平台）：由 Level::start() 依關卡檔放進來，整關都不會消失
	std::vector<std::unique_ptr<Terrain>> terrain;
	// 場上的道具：敵人被打倒時有機率掉出來（OperationCenter::_remove_dead）
	std::vector<std::unique_ptr<Item>> items;
	// 主角。從 Game 搬到這裡，OperationCenter 才能拿它跟敵人做碰撞判定
	std::unique_ptr<Player> player;
	// 鏡頭：畫面左邊緣在世界中的 x 座標。螢幕座標 + camera_x = 世界座標
	double camera_x = 0;
	double camera_y = 0;   // 畫面上緣在世界中的 y（關卡比一個畫面高時，鏡頭也會上下捲動）
	// 鏡頭縮放（12/16）：1 = 原本大小，0.8 = 拉遠一點（看得到更多地圖）。只縮世界，分數、血量這些介面不變。
	// 由 Level::start() 設定：一般關卡 0.8，Boss 房 1.0（Boss 房剛好一個畫面大，拉遠四周會空一圈）
	double zoom = 1.0;
	// 鏡頭看得到的「世界」有多大：畫面 800 寬、zoom 0.8 → 看得到 1000 寬的世界。
	// 凡是「世界座標 + 畫面大小」的地方（鏡頭跟隨、畫面外不畫、子彈飛出畫面……）都要用這兩個，不能用 window_width
	double view_w() const { return window_width / zoom; }
	double view_h() const { return window_height / zoom; }
	// 滑鼠在世界中的位置：先把螢幕座標除以 zoom（縮回世界的比例），再加上鏡頭位置
	double mouse_wx() const { return mouse.x / zoom + camera_x; }
	double mouse_wy() const { return mouse.y / zoom + camera_y; }
	// 這一關的世界有多大（每關不一樣，由 Level::load 設定）
	double world_w = 3200, world_h = 600;
	// 全域幀數：每次 game_update 加 1，所有鉛筆抖動共用同一個節奏
	int tick = 0;
	// 分數與時間：打倒敵人、撿道具、過關加分（OperationCenter 和 Game 加），結算畫面顯示
	int score = 0;
	int level_frames = 0;   // 這一關玩了幾幀（暫停、翻頁時不算）
	int total_frames = 0;   // 這一局總共玩了幾幀
	// 音量（0 ～ 1）：暫停選單調整。音樂 = 背景音樂，音效 = 其他所有聲音
	float music_volume = 0.7f;
	float sfx_volume = 0.7f;
private:
	DataCenter();
};

#endif
