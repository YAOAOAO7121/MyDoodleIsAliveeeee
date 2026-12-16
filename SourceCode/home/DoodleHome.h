#ifndef DOODLEHOME_H_INCLUDED
#define DOODLEHOME_H_INCLUDED

#include <memory>
#include <random>
#include <string>
#include <vector>
#include "Pet.h"
#include "Furniture.h"
#include "../doodle/StrokeRecorder.h"

class SaveBook;

/**
 * 塗鴉的家（12/15，取代原本的儲存簿畫面）：存檔裡的角色住在一個房間裡，可以點、抓、丟、召集。
 *
 * 跟換裝選單（Wardrobe）同一個分工：
 *   DoodleHome 只負責「畫面和操作」：讀滑鼠鍵盤、讓住戶動、畫房間，最後回傳一個 Action；
 *   真正改存檔（刪掉放生的、放進搬來的）由 Game 依 Action 去做。所以家不會改 SaveBook（open 只讀）。
 *
 * 三種模式：
 *   BROWSE  ：從主選單／畫圖畫面打開。選一隻 → 帶牠去冒險，或放生
 *   PICK    ：從換裝站打開。選一隻帶進這一局（不能放生：關卡還在進行中）
 *   MOVE_IN ：家裡滿了又畫了新的。新的站在門口等，選一隻放生讓牠搬進來，或不收牠
 *
 * v2（12/15 晚上）：
 *   - 家具：BROWSE 時按 Decorate（或 Tab）進「裝潢模式」，畫一筆變一件家具，右鍵擦掉。
 *     家具存在 room.txt。這是家自己的資料（不是角色），所以由家自己讀寫；角色的存檔還是交給 Game。
 *   - 住戶之間的互動（打招呼、傳球、一起睡、被撞）寫在這裡的 update_social()：
 *     牽涉兩個以上東西的規則，放在同時擁有它們的那一方（跟 OperationCenter 管碰撞是同一個道理）。
 */
class DoodleHome
{
public:
	enum class Mode { BROWSE, PICK, MOVE_IN };
	enum class Action {
		NONE,
		BACK,        // 離開（BROWSE / PICK）
		ADVENTURE,   // BROWSE：帶 result_doodle() 去冒險
		PICK,        // PICK：帶 result_doodle() 進這一局
		RELEASED,    // BROWSE：result_slot() 那一格的住戶走出門了 → Game 刪掉那一格、存檔
		MOVED_IN,    // MOVE_IN：舊的走了、新的搬進 result_slot() → Game 把 result_doodle() 放進那一格、存檔
		REJECT,      // MOVE_IN：不收新的
	};

	void open(const SaveBook &book, Mode mode, std::shared_ptr<Doodle> newcomer = nullptr);
	Action update();
	void draw() const;

	int result_slot() const { return out_slot; }
	std::shared_ptr<Doodle> result_doodle() const { return out_doodle; }
	Mode get_mode() const { return mode; }
	Pet::Room room() const;                      // 依現在的視窗大小算房間範圍，加上家具（可以站的面、梯子、球）
	bool is_decorating() const { return decorating; }
	const std::vector<Furniture> &get_furniture() const { return furniture; }

	static const char *const ROOM_FILE;          // "./room.txt"

	static constexpr double CLICK_MOVE   = 8;    // 按下後滑鼠移動超過幾 px 就算「拖曳」，不算「點」
	static constexpr double NOTICE_RANGE = 90;   // 游標離身體中心多近，住戶會注意到
	static constexpr double GATHER_GAP   = 80;   // 召集時排成一排的間隔
	static constexpr double GREET_RANGE  = 24;   // 兩隻身體邊緣離多近會打招呼
	static constexpr int    RALLY_MAX    = 6;    // 傳球最多來回幾次（之後就隨便踢）

private:
	// 底部的按鈕
	enum class Btn { ADVENTURE, RELEASE, BACK, TAKE, REJECT, YES, NO, DECORATE, DONE };
	struct Button { Btn id; const char *label; bool enabled; float x, y, w, h; };
	std::vector<Button> buttons() const;         // 依模式、有沒有選、確認框有沒有開，決定現在有哪些按鈕
	bool button_at(double mx, double my, Btn &id) const;   // 滑鼠在哪個（能按的）按鈕上
	Action press(Btn id);                        // 按下某個按鈕（滑鼠或鍵盤都走這裡）

	int pet_at(double mx, double my) const;      // 滑鼠底下最上面的那一隻（沒有 = -1）
	void gather(double mx);                      // 右鍵召集
	void select_step(int dir);                   // 鍵盤左右換選中的那一隻（照畫面上的左右順序）
	void start_release();                        // 確認放生：選中的那隻開始走向門
	bool busy() const;                           // 有人正在走出門／搬進來：這段時間不接受操作

	// ── v2：家具、裝潢、互動 ──
	Action update_decorating(double mx, double my, bool ldown, bool lpress, bool rpress);
	void finish_stroke(const std::vector<Point> &stroke);   // 裝潢模式畫完一筆：變成家具
	void erase(int idx);                         // 擦掉第 idx 件家具
	int  furniture_at(double mx, double my) const;   // 右鍵點到哪一件（球、梯子、架子……最上面的那件）
	int  ball_at(double mx, double my) const;    // 一般模式：滑鼠底下的球
	void load_room();
	void save_room() const;
	void update_social(const Pet::Room &r);      // 住戶之間、住戶跟球
	void kick_ball(Furniture &ball, int ball_idx, Pet &kicker, const Pet::Room &r);

	Mode mode = Mode::BROWSE;
	std::vector<Pet> pets;
	std::unique_ptr<Pet> newcomer;               // MOVE_IN：在門口等的新角色
	int selected = -1;
	bool confirming = false;                     // 「確定要放生嗎？」的框開著
	int leaving_slot = -1;                       // 正在走出門的那隻住在哪一格

	// 滑鼠：按下時壓在哪一隻、有沒有變成拖曳、最近幾幀的位置（放開時算丟出去的速度）
	int press_idx = -1;
	double press_x = 0, press_y = 0;
	bool dragging = false;
	static constexpr int HISTORY = 4;
	double hist_x[HISTORY] = {}, hist_y[HISTORY] = {};
	int hist_n = 0;

	int press_ball = -1;                         // 按下時壓在哪一顆球（furniture 的 index）
	std::mt19937 rng{ 1215 };                    // 踢球的方向、力道（固定種子：測試才穩定）

	std::vector<Furniture> furniture;
	bool decorating = false;
	StrokeRecorder pen;                          // 裝潢模式的筆（跟畫角色、關卡同一個元件）
	bool pen_was_down = false;
	int full_flash = 0;                          // 「家具滿了」的提示還要顯示幾幀
	struct Label { std::string text; double x, y; int timer; };   // 畫完冒出來的「Shelf!」
	std::vector<Label> labels;
	struct Crumb { double x, y, vx, vy; int life; };   // 擦掉時的橡皮擦屑
	std::vector<Crumb> crumbs;

	int frame = 0;
	int door_open = 0;                           // 門開的程度 0～DOOR_FRAMES（動畫用）
	int out_slot = -1;
	std::shared_ptr<Doodle> out_doodle;
};

#endif
