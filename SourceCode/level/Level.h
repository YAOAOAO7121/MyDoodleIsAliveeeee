#ifndef LEVEL_H_INCLUDED
#define LEVEL_H_INCLUDED

#include <functional>
#include <map>
#include <string>
#include <vector>

/**
 * 一個關卡：世界有多大、地形、背景、敵人放在哪、起點和終點，以及鏡頭怎麼跟著主角。
 * 關卡內容不寫死在程式裡，而是從 assets/level/stageN.txt 讀進來。檔案有兩種寫法，可以混用：
 *   1. 關鍵字：一行一個東西，例如「BLOCK 400 300 60 200」（第 1、2 步的格式）
 *   2. 字元地圖：MAP 和 END 之間，一個字元代表一格 CELL × CELL px，直接「畫」出關卡
 * 有字元地圖時，世界大小 = 地圖大小，鏡頭會左右、上下捲動；沒有的話就是 3200 × 600 的橫向關卡。
 */
class Level
{
public:
	static constexpr double DEFAULT_WIDTH = 3200;   // 沒有字元地圖時的世界寬度（= 4 個畫面寬）
	static constexpr double GROUND_Y = 500;         // 沒有字元地圖時的地面高度，剛好對齊筆記本的一條橫線
	static constexpr double CELL = 50;              // 字元地圖的一格有多大（= 筆記本兩條橫線）
	static constexpr int    COUNT = 6;              // 總共幾關（第 6 關是 Boss 房）

	void load(int number);     // 讀第 number 關的關卡檔（只讀資料，還不放地形和敵人）
	void start();              // 依讀到的資料放好地形、敵人、主角，鏡頭回到起點
	void update();             // 每幀：鏡頭跟著主角、主角走近時讓紅筆開始批改
	void update_camera();      // 鏡頭平滑地跟著主角（左右、上下）
	bool reached_goal() const; // 主角碰到終點旗子了嗎
	void snap_camera();        // 鏡頭直接跳到該在的位置（換關、視窗大小改變時）（Boss 房：Boss 被打倒一陣子之後）
	bool player_fell() const;  // 主角掉出世界底部了嗎（掉進坑）
	double get_checkpoint_x() const { return checkpoint_x; }   // 掉坑後回到哪裡：身體中心 x
	double get_checkpoint_y() const { return checkpoint_y; }   // 掉坑後回到哪裡：腳底 y

	void draw_background();    // 紙（筆記本或考卷，含考題、紅筆批改）；世界座標，要在鏡頭變換下呼叫
	void draw_map();           // 字元地圖的方塊外觀（一格一格畫，接縫才不會有框線）＋提示文字、虛線
	void draw_goal();          // 終點旗子（世界座標）
	void draw_station_prompt();// 站在換裝站上時，主角頭上的「Press E to redraw」（要畫在主角之後）
	bool at_station() const { return touching >= 0; }   // 主角現在站在換裝站上嗎
	void use_station();        // 在換裝站換了身體：只能用一次的站（Boss 房）次數 -1
	void draw_title();
	void draw_victory();       // Boss 打倒後的「100」印章（螢幕座標，12/21）         // 右上角的關卡名稱（螢幕座標）
	int  get_number() const { return number; }
	bool is_boss_fight() const { return boss_fight; }   // Boss 房嗎（選背景音樂用）

private:
	// 關卡檔裡的一個東西（敵人或地形）：種類 + 參數。load() 只把它記下來，start() 時才真的 new 出來。
	// 分開的好處：load() 只負責「讀資料」、不碰遊戲世界；建立物件統一在 start()，
	// 而且檔案讀到一半發現寫錯，也不會留下一半已經放進場上的敵人
	struct Spawn {
		std::string type;          // "BUG"、"ERASER"、"PLANE"、"PIT"、"BLOCK"、"LEDGE"
		std::vector<double> args;  // 建構子要的數字
	};

	// 提示：地圖上的數字 1~9 標出位置，關卡檔的「HINT 數字 文字」給內容
	struct HintSpot { int n; double x, y; };
	// 虛線：地圖上連續的 - ，告訴玩家「在這裡畫」
	struct Guide { double x1, x2, y; };
	// 考卷上印的題目
	struct Problem { double x, y; std::string text; };
	// 紅筆批改：主角走近時才開始「寫上去」。start = 開始寫的那一幀（關卡時鐘，-1 = 還沒開始）
	struct RedMark { char type; double x, y, size; std::string note; int start = -1; };
	// 換裝站：x = 中心，from_y = 從這個高度往下找地面，feet = 找到的地面（start() 時才算得出來）
	// uses：還能用幾次（-1 = 無限；Boss 房的站只能用 1 次，12/21）
	struct Station { double x, from_y, feet = 0; int uses = -1; };

	char map_at(int col, int row) const;   // 地圖上 (col, row) 的字元；超出地圖範圍回傳 '.'
	void build_map();                      // 把字元地圖變成地形、敵人、起點、終點
	// 把相鄰、符合條件的格子合併成大矩形，每個矩形呼叫一次 emit(左欄, 上列, 寬幾格, 高幾格)
	void merge_cells(const std::function<bool(int, int)> &match, const std::function<void(int, int, int, int)> &emit) const;
	void build_gates();                    // Y 閘門分組、T 開關找最近的那一組（12/21）
	void erase_floor();                    // Boss 批改完地板：% 地板變成坑（12/21）
	void draw_floor_marks();               // Boss 批改地板中：在 % 地板上一個一個打紅叉
	void build_exam();                     // 考卷主題：排好題目和紅筆批改的位置
	void draw_exam();
	void draw_hints();
	void draw_stations();
	double camera_target_x() const;
	double camera_target_y() const;

	int number = 1;
	std::string theme = "notebook";   // 背景樣式（第 3b 步才會用到）
	std::string title;                // 右上角顯示的名稱
	std::vector<Spawn> spawns;        // 敵人（關鍵字格式）
	std::vector<Spawn> shapes;        // 地形：坑、方塊、平台（關鍵字格式）
	std::vector<std::string> map;     // 字元地圖，一個字串 = 一列；空的 = 這關沒有字元地圖
	int map_cols = 0;
	std::map<int, std::string> hint_text;   // 數字 → 提示文字（| 代表換行）
	std::vector<HintSpot> hint_spots;
	std::vector<Guide> guides;
	std::vector<Problem> problems;
	std::vector<RedMark> marks;
	std::vector<double> station_xs;   // 關鍵字「STATION x」寫的換裝站
	std::vector<Station> stations;    // 這一關所有換裝站（關鍵字 + 地圖上的 R），start() 時建好
	int touching = -1;                // 主角正站在第幾座換裝站上（-1 = 沒有）。存編號不存指標

	// 關卡自己的時鐘：只在 update() 裡加一。暫停、換裝選單時 update() 不會被呼叫，
	// 時鐘就停住，紅筆動畫也跟著停住（以前用 DC->tick，暫停時還在走）
	int clock = 0;
	// Boss 房：關卡檔有 BOSS 這一行就是 Boss 房。沒有終點旗子，場上的敵人全部被打倒就過關
	bool boss_fight = false;
	int boss_down = 0;                // Boss 倒下後過了幾幀（留一點時間給玩家看到「打贏了」再翻頁）
	int boss_id = -1;                 // Boss 的敵人編號（找到牠、問牠批改地板的進度）。存編號不存指標：Boss 被打倒刪掉後指標會失效
	double floor_mark = -1;           // Boss 批改地板的進度（-1 = 還沒開始）
	bool floor_erased = false;        // % 地板已經被劃掉了

	double start_x = 140;             // 起點：身體中心 x
	double start_from_y = -1e9;       // 起點：從這個高度往下找地面（-1e9 = 那一直線上最上面的表面）
	double goal_x = DEFAULT_WIDTH - 100;   // 終點旗桿的 x
	double goal_from_y = -1e9;
	double goal_y = GROUND_Y;              // 終點旗子底部（start() 時才算得出來，因為要先有地形）
	double checkpoint_x = 140, checkpoint_y = GROUND_Y;   // 檢查點：起點，經過換裝站時更新
};

#endif
