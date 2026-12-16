#ifndef FURNITURE_H_INCLUDED
#define FURNITURE_H_INCLUDED

#include <string>
#include <vector>
#include "../shapes/Point.h"
#include "Pet.h"

/**
 * 塗鴉的家的家具（12/15 晚上，v2）：在裝潢模式畫一筆，辨識成哪一種就變成哪一種。
 *
 * 辨識直接用關卡的 ShapeClassifier::classify_stroke()：同一套規則，玩家在關卡裡學會的畫法在家裡也通用。
 *   橫線 PLATFORM → SHELF  架子（單向平台，可以站）
 *   彈簧 SPRING   → BED    彈簧床（放在地板上，踩上去會被彈起來）
 *   閉合 BALL     → BALL   球（唯一會動的：重力、滾、彈）
 *   直線 WALL     → LADDER 梯子（家裡如果有牆會把住戶關住，所以改成梯子）
 *   認不出來 NONE → ART    壁畫（照原樣留在牆上，住戶不理它）
 *
 * 一個 Furniture 物件就是一件家具；不同種類用到的欄位不一樣（見下面的「形狀」）。
 * 為什麼不寫成繼承（Shelf、Bed、Ball……各一個類別）？五種家具的差別只有「形狀怎麼算、怎麼畫」，
 * 而且要放在同一個 vector 裡存檔、擦掉；用 enum + switch 比較短、也不用 unique_ptr。
 * （敵人那邊用繼承，是因為每種敵人的「行為」差很多，每隻都有自己的 update。）
 */
class Furniture
{
public:
	enum class Kind { SHELF, BED, BALL, LADDER, ART };
	static constexpr int MAX = 15;               // 家裡最多幾件（使用者決定）

	// 畫完的一筆 → 家具。room：限制在房間裡（架子不能畫到地板下面、床一定放在地板上……）
	static Furniture from_stroke(const std::vector<Point> &stroke, const Pet::Room &room);
	Furniture(Kind kind, const std::vector<Point> &stroke, const Pet::Room &room);

	void update(const Pet::Room &room);          // 只有球會動
	void draw(int frame) const;
	bool contains(double mx, double my) const;   // 右鍵擦掉、抓球
	void fit(const Pet::Room &room);             // 房間變窄了（離開全螢幕）：整件往裡面挪，不要卡在門上

	// 球被踢、被丟
	void kick(double vx, double vy);
	void grab(double mx, double my);
	void drag_to(double mx, double my);
	void release(double vx, double vy);
	bool is_held() const { return held; }
	double speed() const;
	void squash_bed() { squash = 10; }           // 有人在上面彈：彈簧壓一下的動畫

	// 存檔（room.txt）：一行一件，「F 種類 點數 x y x y ...」
	std::string to_line() const;
	static bool from_line(const std::string &line, const Pet::Room &room, std::vector<Furniture> &into);   // 讀得懂就加進 into
	static const char *kind_name(Kind k);

	Kind kind;
	std::vector<Point> stroke;   // 原本畫的那一筆（ART 照畫；BALL 存相對圓心的位置，轉著畫）

	// ── 形狀 ──
	double x0 = 0, x1 = 0, y = 0;     // SHELF：板子左右端、高度；BED：床面左右端、高度；LADDER：x0 = 梯子的 x，y = 頂端
	double bx = 0, by = 0, r = 0;     // BALL：圓心、半徑
	double vx = 0, vy = 0, spin = 0;  // BALL：速度、轉了幾度（畫的時候把那一筆轉起來）
	int kick_cd = 0;                  // BALL：剛被踢過，幾幀內不能再踢（不然一碰就連踢好幾下）
	int rally = 0;                    // BALL：這次傳了幾次（停下來就歸零）
	double bottom = 0;                // BED、LADDER：底端（地板）
	double ox = 0, oy = 0;            // BALL：畫的那一筆原本的中心（轉著畫的時候以它為軸）

private:
	void shape_from_stroke(const Pet::Room &room);
	bool held = false;
	double grab_dx = 0, grab_dy = 0;
	int squash = 0;
};

#endif
