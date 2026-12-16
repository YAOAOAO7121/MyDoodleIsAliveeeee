#ifndef PET_H_INCLUDED
#define PET_H_INCLUDED

#include <memory>
#include <random>
#include <vector>
#include "../doodle/Doodle.h"
#include "../doodle/ShapeClassifier.h"

/**
 * 塗鴉的家（12/15）裡的一隻住戶。
 *
 * 為什麼不直接用 Player？Player 綁著炭粉、血量、地形、射擊、DC->player，在家裡全部用不到；
 * 住戶只需要「在一個房間裡走來走去、被點、被丟」，所以另外寫一個小類別，只重用 Doodle 的圖。
 * 走路速度和跳躍高度照遊戲裡的體型數值打折：TALL 在家裡也跳最高、LONG 也走最慢，看得出個性。
 *
 * 座標：x = 身體中心、y = 腳底（跟 Player 的 center_x / bottom 一樣）。
 *
 * v2（12/15 晚上）：
 *  - 房間裡有家具了：住戶可以站在「面」上（地板、架子），被彈簧床彈、爬梯子、去踢球。
 *    Pet 只知道 Room 告訴牠的東西（哪裡有面、梯子、球），不知道 Furniture 這個類別 —— 家具怎麼畫、怎麼存都跟牠無關。
 *  - 發呆完不再只是亂走，會自己挑一個「活動」（Plan）。
 *  - 跟別隻的互動（打招呼、傳球、一起睡、被撞）由 DoodleHome 判斷，再呼叫這裡的 greet()、knock() ……
 *    因為那些規則牽涉兩隻以上，只有同時擁有大家的 DoodleHome 看得到。
 *  - 頭上的符號不再有對話框：淡入、往上飄、淡出。
 */
class Pet
{
public:
	// 可以站的面：地板以外的架子、彈簧床（bouncy）。只有從上面掉下來才會站上去（單向平台，跟關卡的 = 一樣）
	struct Surface { double x0, x1, y; bool bouncy; };
	// 梯子：x、頂端、底端（地板）；shelf = 頂端接著第幾個面（-1 = 沒接到架子，爬上去也沒地方站）
	struct Ladder { double x, top, bottom; int shelf; };
	struct Ball { double x, y, r; };

	// 房間的範圍和裡面的東西：由 DoodleHome 每幀算好傳進來（全螢幕時房間會變寬）
	struct Room {
		double left, right, floor, door_x;
		double top = 104;                  // 牆的上緣（家具只能畫在這下面）
		std::vector<Surface> surfaces;
		std::vector<Ladder> ladders;
		std::vector<Ball> balls;
	};

	enum class State {
		IDLE,    // 站著發呆，時間到就挑下一個活動
		WALK,    // 走向 target_x（要去做什麼看 plan）
		SLEEP,   // 太久沒人理：原地睡覺，頭上 zzz
		AIR,     // 在空中：被點了跳起來、被丟出去、跳上架子、從架子邊緣掉下來
		HELD,    // 被滑鼠抓著
		COME,    // 被右鍵召集：走到 target_x，到了冒愛心
		CLIMB,   // 爬梯子（climb_dir：-1 往上、+1 往下）
		GREET,   // 跟別隻打招呼：面對面、跳一下
		LEAVE,   // 被放生：走到門口 → 揮手 → 不見
		ENTER,   // 搬進來：從門口走進來
		WAIT,    // 站在門口等（家裡滿了，等著有人搬走）：不會自己亂走
		GONE,    // 已經走出門了（DoodleHome 看到就把牠拿掉）
	};
	// WALK 的目的
	enum class Plan { WANDER, BALL, BED, SHELF, LADDER_UP, LADDER_DOWN, HOP_DOWN, SLEEP_NEAR };
	// 頭上的符號：字型沒有 ♪ 和愛心，所以全部用線條畫（見 Pet.cpp 的 draw_bubble）
	enum class Bubble { NONE, NOTE, HEART, BANG, QUESTION, ZZZ };

	Pet(std::shared_ptr<Doodle> doodle, int slot, double x, double floor_y);

	void update(const Room &room);
	void draw(bool selected) const;

	// ── 滑鼠操作（DoodleHome 判斷好是哪一種，再叫對應的函式）──
	bool contains(double mx, double my) const;      // 滑鼠有沒有點在牠身上
	void poke();                                    // 點一下：跳起來 + 冒一個符號
	void grab(double mx, double my);                // 開始被抓著：記住抓的是身體的哪裡
	void drag_to(double mx, double my);             // 抓著移動
	void throw_with(double vx, double vy);          // 放開：用滑鼠的速度丟出去
	void notice(double mx);                         // 游標靠近：停下來、轉向游標、冒「!」
	void forget_cursor() { noticed = false; }       // 游標離開了：下次靠近會再冒一次「!」
	void call_to(double x);                         // 右鍵召集：走到 x
	void leave();                                   // 放生：走出門
	void enter(double target_x);                    // 搬進來：從門口走到 target_x
	void wait_at_door(double door_x);               // 站在門口等，頭上一直冒「?」
	void step_aside(double x) { target_x = x; }     // 等的時候讓路：走到 x 繼續等（有人要從門口出去）

	// ── 跟別隻、跟球（DoodleHome 呼叫）──
	void greet(double other_x);                     // 打招呼：面向對方、跳一下、冒 ♪ 或愛心
	void knock(double dir);                         // 被飛過來的住戶撞到：嚇一跳往 dir 方向跳開
	void chase_ball(int idx);                       // 去追第 idx 顆球（傳球：球朝牠滾過來）
	void kicked();                                  // 剛踢到球：這次的「去踢球」結束
	void sleep_beside(double x, bool face_left);    // 想睡了：走到 x（睡著的那隻旁邊）再睡
	void bounce_off(double dir);                    // 飛行中撞到別隻：自己往回彈

	bool can_interact() const;                      // 走出門、正在搬進來的時候不能點
	bool is_calm() const { return state == State::IDLE || state == State::WALK || state == State::SLEEP; }
	bool on_floor(const Room &room) const { return y >= room.floor - 0.5; }
	bool can_greet() const;                         // 現在可以打招呼嗎（有空、冷卻好了）
	bool is_sleepy() const;                         // 快睡著了（再 4 秒）
	bool wants_ball(int idx) const { return state == State::WALK && plan == Plan::BALL && plan_idx == idx; }
	bool is_flying_fast() const;                    // 被丟出去、飛得很快（撞到別人會把人撞開）
	int  bounced_on() const { return bounce_surface; }   // 這一幀在第幾個面上彈了一下（-1 = 沒有）：彈簧床的動畫用

	State get_state() const { return state; }
	Plan  get_plan() const { return plan; }
	Bubble get_bubble() const { return bubble; }
	double get_x() const { return x; }
	double get_y() const { return y; }
	double get_w() const { return w; }
	double get_vx() const { return vx; }
	double top() const { return y - h; }
	double center_y() const { return y - h / 2; }
	bool facing_left() const { return face_left; }
	int get_slot() const { return slot; }
	void set_slot(int s) { slot = s; }
	std::shared_ptr<Doodle> get_doodle() const { return doodle; }
	DoodleType get_type() const { return type; }
	double max_jump() const;                        // 自己跳得到多高（px）：挑架子用

	static constexpr double GRAVITY = 0.6;          // 跟遊戲裡一樣
	static constexpr int    SLEEP_AFTER = 900;      // 至少 15 秒沒人理才會睡著（每隻再多隨機 0～10 秒，才不會全部同時睡）
	static constexpr double BED_SPEED = 11;         // 在彈簧床上彈起來的速度（大約 100 px 高）

private:
	void say(Bubble b, int frames);
	void wake();                                    // 有人理牠：重新算睡意；睡著的話叫醒
	void walk_toward(double tx, double speed);      // 往 tx 走一步；到了回傳前會把 x 設成 tx
	void land(const Room &room, const Surface *s, int si);   // AIR 落在某個面上（s = nullptr 是地板）
	void start_falling(State resume);               // 腳下沒東西了：開始掉；落地後回到 resume（LEAVE、COME 要繼續）
	int  surface_under(const Room &room) const;     // 腳下是第幾個面（-1 = 地板，-2 = 什麼都沒有）
	void choose_activity(const Room &room);         // 發呆完：挑下一件事
	void arrive(const Room &room);                  // WALK 走到 target_x 了：看 plan 決定接下來做什麼
	void go(Plan p, double tx, int idx = -1);       // 開始走去做某件事
	void draw_bubble() const;

	std::shared_ptr<Doodle> doodle;   // 跟 SaveBook 共用同一隻（shared_ptr）
	int slot;                         // 住在儲存簿的第幾格（放生時 Game 要知道刪哪一格）
	DoodleType type;
	const DoodleTraits *traits;
	double w, h;                      // 身體大小（Doodle 的邏輯大小）

	double x, y;                      // 身體中心 x、腳底 y
	double vx = 0, vy = 0;
	double target_x = 0;
	bool face_left = false;
	State state = State::IDLE;
	State resume = State::IDLE;       // 在空中的時候：落地後要回到哪個狀態
	Plan plan = Plan::WANDER;
	int plan_idx = -1;                // 要去的球、梯子、面是第幾個
	int plan_timer = 0;               // 這件事最多再做幾幀（追不到球就放棄）
	int climb_dir = 0;
	int bounces_left = 0;             // 在彈簧床上還要彈幾下
	int bounce_surface = -1;
	int timer = 0;                    // 目前狀態還剩幾幀（IDLE 等多久、LEAVE 揮手多久……）
	int bored = 0;                    // 幾幀沒人理了（到 sleep_at 就睡）
	int sleep_at = SLEEP_AFTER;       // 這隻什麼時候睡（每次醒來重新抽）
	int greet_cd = 0;                 // 打完招呼要過多久才會再打
	int frame = 0;                    // 動畫用
	double walk_phase = 0;
	int squash = 0;                   // 落地壓扁還剩幾幀
	double swing = 0;                 // 被抓著時跟著滑鼠甩的角度
	double grab_dx = 0, grab_dy = 0;  // 抓的位置相對於（x, y）
	double last_mx = 0;               // 上一幀滑鼠 x：算甩的角度
	double prev_y = 0;                // 上一幀的腳底：判斷「從上面穿過某個面」
	bool noticed = false;             // 這次游標靠近已經冒過「!」了
	bool dizzy = false;               // 被丟得很用力：落地後頭上冒「?」
	bool thrown = false;              // 是被滑鼠丟出去的（撞到別人才會把人撞開）
	bool sleep_face = false;          // SLEEP_NEAR：到了之後面向哪邊（面向睡著的那隻）
	Bubble bubble = Bubble::NONE;
	int bubble_timer = 0;             // 符號還剩幾幀
	int bubble_life = 1;              // 符號總共顯示幾幀（淡入淡出用）
	std::mt19937 rng;                 // 每隻自己一顆亂數：用 slot 當種子，同一隻每次行為都一樣好測試
};

#endif
