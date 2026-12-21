#include "Level.h"
#include "../render/Render.h"
#include "../Utils.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../doodle/Sketch.h"
#include "../enemy/ScribbleBug.h"
#include "../enemy/EraserMonster.h"
#include "../enemy/PaperPlane.h"
#include "../enemy/RedPenBoss.h"
#include "../terrain/Block.h"
#include "../terrain/Ledge.h"
#include "../terrain/Special.h"
#include "../item/Item.h"
#include "../effect/Burst.h"
#include "../effect/Juice.h"
#include "../audio/Sfx.h"
#include "../effect/RedPen.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <allegro5/allegro_primitives.h>

namespace {
	// 筆記本的樣式
	constexpr double LINE_GAP      = 25;    // 橫線間距
	constexpr double FIRST_LINE_Y  = 100;   // 第一條橫線的高度（100 + 25 × 16 = 500，剛好是地面）
	constexpr double MARGIN_X      = 70;    // 紅色邊線的位置（只在世界最左邊出現一次）
	constexpr double GROUND_BOTTOM = 700;   // 地面方塊的底：比畫面（600）還深，看起來是一整片
	constexpr double HATCH_GAP     = 14;    // 方塊斜線的間距（跟地面方塊一樣，接起來才對得齊）

	constexpr double CAMERA_FOLLOW = 0.12;  // 鏡頭每幀追上「目標位置」的比例（越大越緊）
	constexpr double LEVEL_ZOOM    = 0.8;   // 一般關卡的鏡頭縮放（12/16）：看得到約 20 × 15 格，原本 16 × 12

	ALLEGRO_COLOR paper()  { return al_map_rgb(250, 248, 240); }
	ALLEGRO_COLOR blue()   { return al_map_rgb(175, 200, 230); }
	ALLEGRO_COLOR red()    { return al_map_rgb(230, 130, 130); }
	ALLEGRO_COLOR pencil() { return al_map_rgb(40, 40, 40); }
	ALLEGRO_COLOR shade()  { return al_map_rgb(190, 188, 180); }
	ALLEGRO_COLOR desk()   { return al_map_rgb(122, 98, 76); }   // 坑：紙破了，看到底下的木頭桌面
	ALLEGRO_COLOR exam_paper() { return al_map_rgb(253, 253, 249); }   // 考卷：比筆記本白，沒有橫線
	ALLEGRO_COLOR printed()    { return al_map_rgb(125, 125, 125); }   // 考卷上印的字：淡灰色
	ALLEGRO_COLOR hint_ink()   { return al_map_rgb(85, 85, 85); }      // 提示文字：比主角的鉛筆淡一點

	// 考卷上的題目（英文：模板字型不支援中文）
	const char *PROBLEMS[] = {
		"3x + 5 = 20,  x = ?", "7 x 8 = ?", "(x + 2)(x - 3) = ?", "Simplify 12/18",
		"2^5 = ?", "15% of 80 = ?", "sqrt(144) = ?", "1/2 + 1/3 = ?",
		"Area of a circle, r = 3", "-4 + 9 = ?", "If y = 2x + 1, x = 4, y = ?", "0.25 x 12 = ?",
	};
	constexpr int PROBLEM_COUNT = sizeof(PROBLEMS) / sizeof(PROBLEMS[0]);

	constexpr double MARK_NEAR_X  = 380;   // 主角水平距離多近，紅筆開始批改
	constexpr double MARK_NEAR_Y  = 450;
	constexpr int    CROSS_FRAMES = 24;    // 打一個叉要幾幀（約 0.4 秒，兩筆各 0.2 秒）
	constexpr int    CIRCLE_FRAMES = 22;
	constexpr int    NOTE_FADE    = 12;    // 批改完，旁邊的「-5」淡入要幾幀
	constexpr double HEADER_X       = 240;   // 卷頭（MATH TEST、Name、Score）的位置
	constexpr double HEADER_Y2      = 52;
	constexpr double HEADER_SCORE_X = 470;

	// 提示文字的排版。draw_hints()「畫字」和 build_exam()「避開提示」用的是同一組數字：
	// 只要改這裡，兩邊就一起變，不會發生「字畫在這裡、題目卻在躲另一個地方」
	constexpr double HINT_LINE_H = 28;    // 一行字多高
	constexpr double HINT_LIFT   = 8;     // 整段往上提多少（字的底下不要貼著地形）
	constexpr double HINT_CLEAR  = 20;    // 題目和提示之間至少留多少空白
	// 一題佔多大：題目文字 + 底下的作答線（線從 x+20 畫到 x+300，在 y+46）
	constexpr double PROBLEM_W  = 300;
	constexpr double PROBLEM_H  = 50;
	constexpr double MARK_RIGHT = 430;    // 紅筆批改最右邊到哪：叉叉在 x+360，旁邊的「-5」再往右約 70

	// 把提示文字照 | 拆成一行一行，頭尾的空白去掉
	std::vector<std::string> split_hint(const std::string &text) {
		std::vector<std::string> lines;
		std::stringstream ss(text);
		for(std::string part; std::getline(ss, part, '|'); ) {
			while(!part.empty() && part.front() == ' ') part.erase(part.begin());
			while(!part.empty() && part.back() == ' ') part.pop_back();
			lines.push_back(part);
		}
		return lines;
	}

	// 換裝站：一塊躺在地上的粉紅色大橡皮擦
	constexpr int BOSS_OUTRO = 150;         // Boss 倒下後等幾幀才翻頁（12/21：90 → 150，多留時間看蓋章）
	constexpr int STAMP_SLAM = 7;           // 印章從大到小「砸」下來要幾幀

	constexpr double STATION_HALF_W = 55;   // 半寬
	constexpr double STATION_H      = 30;   // 高
	constexpr double STATION_REACH  = 150;  // 主角腳底在站的地面以上多高之內，都算「站在站上」（跳起來也算）

	// 每種東西在關卡檔裡要寫幾個數字。寫錯數量的那一行會被跳過，並在終端機印出警告
	const std::map<std::string, size_t> ENEMY_ARGS = {
		{ "BUG",    3 },   // 出生x 巡邏左界 巡邏右界
		{ "ERASER", 3 },   // 出生x 巡邏左界 巡邏右界
		{ "PLANE",  1 },   // 活動中心x
		{ "BOSS",   2 },   // 紅筆老師左右移動的範圍：左x 右x
	};
	const std::map<std::string, size_t> TERRAIN_ARGS = {
		{ "PIT",    2 },   // 左x 右x（這段沒有地面）
		{ "BLOCK",  4 },   // 左上x 左上y 寬 高
		{ "LEDGE",  3 },   // 左x 上緣y 寬
	};

	// 斜線陰影：畫「x + y = 常數」這一族 45 度斜線，只畫落在矩形 [l, r] × [t, b] 裡的那一段。
	// 常數都取 HATCH_GAP 的倍數：不管矩形怎麼切，相鄰的矩形斜線都會剛好接起來
	void hatch_rect(double l, double t, double r, double b) {
		for(double c = std::ceil((l + t) / HATCH_GAP) * HATCH_GAP; c < r + b; c += HATCH_GAP) {
			// 線上的點 (x, c - x)：x 要在 [l, r] 裡，y = c - x 要在 [t, b] 裡 → x 在 [c - b, c - t] 裡
			const double xa = std::max(l, c - b), xb = std::min(r, c - t);
			if(xa < xb) al_draw_line(xa, c - xa, xb, c - xb, shade(), 1.5);
		}
	}
}

void Level::load(int n) {
	number = n;
	theme = "notebook";
	title.clear();
	spawns.clear();
	shapes.clear();
	map.clear();
	map_cols = 0;
	hint_text.clear();
	hint_spots.clear();
	guides.clear();
	problems.clear();
	marks.clear();
	station_xs.clear();
	boss_fight = false;
	start_x = 140;
	start_from_y = -1e9;
	goal_x = DEFAULT_WIDTH - 100;
	goal_from_y = -1e9;

	const std::string path = "./assets/level/stage" + std::to_string(n) + ".txt";
	std::ifstream file(path);
	GAME_ASSERT(file.is_open(), "failed to open level file %s\n", path.c_str());

	std::string line;
	int line_no = 0;
	bool in_map = false;
	while(std::getline(file, line)) {
		++line_no;
		if(!line.empty() && line.back() == '\r') line.pop_back();   // Windows 換行多一個 \r

		// 字元地圖：MAP 和 END 之間的每一行原封不動存起來。
		// 要在「切掉 # 註解」之前處理，因為 # 在地圖裡是方塊，不是註解
		if(in_map) {
			if(line == "END") in_map = false;
			else              map.push_back(line);
			continue;
		}
		if(line == "MAP") { in_map = true; continue; }

		const size_t hash = line.find('#');
		if(hash != std::string::npos) line.erase(hash);   // 把註解切掉

		// istringstream：把一行字串當成輸入，像 cin 一樣用 >> 一個一個拆出來
		std::istringstream in(line);
		std::string key;
		if(!(in >> key)) continue;   // 空行或整行都是註解

		if(key == "THEME") {
			in >> theme;
		} else if(key == "TITLE") {
			std::getline(in >> std::ws, title);   // 標題可以有空白，所以讀「這一行剩下的全部」
			while(!title.empty() && std::isspace(static_cast<unsigned char>(title.back())))
				title.pop_back();                 // 切掉註解後，尾巴可能剩下空白
		} else if(key == "GOAL") {
			in >> goal_x;
		} else if(key == "STATION") {
			double x;
			if(in >> x) station_xs.push_back(x);
			else std::fprintf(stderr, "[%s:%d] STATION needs 1 number - skipped\n", path.c_str(), line_no);
		} else if(key == "HINT") {
			// HINT 數字 文字：文字讀「這一行剩下的全部」，| 是換行
			int n = 0;
			std::string text;
			if(!(in >> n) || n < 1 || n > 9) {
				std::fprintf(stderr, "[%s:%d] HINT needs a number 1-9 - skipped\n", path.c_str(), line_no);
				continue;
			}
			std::getline(in >> std::ws, text);
			while(!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
			hint_text[n] = text;
		} else if(ENEMY_ARGS.count(key) || TERRAIN_ARGS.count(key)) {
			// 敵人和地形的格式一樣：關鍵字後面接一串數字。只差在要幾個數字、存到哪個清單
			const bool is_enemy = ENEMY_ARGS.count(key);
			const size_t need = is_enemy ? ENEMY_ARGS.at(key) : TERRAIN_ARGS.at(key);
			Spawn s{ key, {} };
			double v;
			while(in >> v) s.args.push_back(v);
			if(s.args.size() != need) {
				// 轉成 int 再用 %d 印：Windows 舊版 MinGW 的 printf 不一定認得 size_t 專用的 %zu
				std::fprintf(stderr, "[%s:%d] %s needs %d numbers, got %d - skipped\n",
					path.c_str(), line_no, key.c_str(), static_cast<int>(need), static_cast<int>(s.args.size()));
				continue;
			}
			(is_enemy ? spawns : shapes).push_back(s);
		} else {
			// 不認得的關鍵字先跳過、不當掉：之後的小步會一個一個加進來
			std::fprintf(stderr, "[%s:%d] unknown keyword '%s' - skipped\n",
				path.c_str(), line_no, key.c_str());
		}
	}
	if(in_map) std::fprintf(stderr, "[%s] MAP has no END - read to end of file\n", path.c_str());

	// 每一列長度不一定一樣（行尾的空白常常被編輯器刪掉）：以最長的那列為準
	for(const std::string &row : map) map_cols = std::max(map_cols, static_cast<int>(row.size()));
}

char Level::map_at(int col, int row) const {
	if(row < 0 || row >= static_cast<int>(map.size())) return '.';
	if(col < 0 || col >= static_cast<int>(map[row].size())) return '.';
	const char c = map[row][col];
	return (c == ' ') ? '.' : c;   // 空白跟 . 一樣是空地
}

void Level::merge_cells(const std::function<bool(int, int)> &match, const std::function<void(int, int, int, int)> &emit) const {
	// 貪心法：從左上往右下掃，遇到還沒用過、符合條件的格子，先往右延伸到最寬，
	// 再一列一列往下延伸，直到下一列這一整段不全符合為止
	// （12/21 從原本只處理 # 的程式抽出來：#、%、D、L、X、Y 都用同一套，條件用 match 傳進來）
	const int rows = static_cast<int>(map.size());
	std::vector<std::vector<bool>> used(rows, std::vector<bool>(map_cols, false));
	for(int r = 0; r < rows; ++r) {
		for(int c = 0; c < map_cols; ++c) {
			if(used[r][c] || !match(c, r)) continue;
			int w = 0;
			while(c + w < map_cols && !used[r][c + w] && match(c + w, r)) ++w;
			int h = 1;
			for(bool ok = true; ok && r + h < rows; ) {
				for(int k = 0; k < w; ++k)
					if(used[r + h][c + k] || !match(c + k, r + h)) { ok = false; break; }
				if(ok) ++h;
			}
			for(int i = 0; i < h; ++i)
				for(int k = 0; k < w; ++k) used[r + i][c + k] = true;
			emit(c, r, w, h);
		}
	}
}

void Level::build_map() {
	DataCenter *DC = DataCenter::get_instance();
	const int rows = static_cast<int>(map.size());
	auto is = [this](char ch) { return [this, ch](int c, int r) { return map_at(c, r) == ch; }; };   // 「這格是 ch 嗎」

	// 1. 方塊：把相鄰的 # 合併成大塊的矩形，碰撞判斷才不用一格一格做
	merge_cells(is('#'), [DC](int c, int r, int w, int h) {
		DC->terrain.push_back(std::make_unique<Block>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL, Block::Style::HIDDEN));
	});
	// 1b. 特殊地形（12/21）：跟 # 一樣合併成矩形，只是做出來的類別不同
	merge_cells(is('%'), [DC](int c, int r, int w, int h) {   // Boss 會劃掉的地板：平常就是方塊
		auto b = std::make_unique<Block>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL, Block::Style::HIDDEN);
		b->make_erasable();
		DC->terrain.push_back(std::move(b));
	});
	merge_cells(is('D'), [DC](int c, int r, int w, int h) {
		DC->terrain.push_back(std::make_unique<DraftWall>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL));
	});
	merge_cells(is('L'), [DC](int c, int r, int w, int h) {
		DC->terrain.push_back(std::make_unique<PaperSlit>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL));
	});
	merge_cells(is('X'), [DC](int c, int r, int w, int h) {
		DC->terrain.push_back(std::make_unique<NoDrawZone>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL));
	});
	build_gates();   // Y 和 T 要先分組，另外處理

	// 2. 平台：同一列連續的 = 合成一條，平台上緣 = 那一格的上緣
	for(int r = 0; r < rows; ++r) {
		for(int c = 0; c < map_cols; ) {
			if(map_at(c, r) != '=') { ++c; continue; }
			int w = 0;
			while(map_at(c + w, r) == '=') ++w;
			DC->terrain.push_back(std::make_unique<Ledge>(c * CELL, r * CELL, w * CELL));
			c += w;
		}
	}

	// 2b. 虛線：同一列連續的 - 合成一條，畫在格子的底部（通常就是地面的高度）
	for(int r = 0; r < rows; ++r) {
		for(int c = 0; c < map_cols; ) {
			if(map_at(c, r) != '-') { ++c; continue; }
			int w = 0;
			while(map_at(c + w, r) == '-') ++w;
			guides.push_back({ c * CELL, (c + w) * CELL, (r + 1) * CELL });
			c += w;
		}
	}

	// 3. 起點、終點、敵人：一定要在地形之後，因為要「從這一格往下找表面站上去」
	std::set<char> warned;
	for(int r = 0; r < rows; ++r) {
		for(int c = 0; c < map_cols; ++c) {
			const char ch = map_at(c, r);
			const double x = c * CELL, y = r * CELL;   // 這一格的左上角
			switch(ch) {
				case '.': case '#': case '=': case '~': case '-': break;
				case '%': case 'D': case 'L': case 'X': case 'Y': case 'T': break;   // 上面已經做好了
				case 'C': DC->items.push_back(Item::floating(ItemType::CHARCOAL, x + CELL / 2, y + CELL / 2)); break;
				case 'S': start_x = x + CELL / 2; start_from_y = y; break;
				case 'G': goal_x = x + CELL / 2; goal_from_y = y; break;
				case 'R': stations.push_back({ x + CELL / 2, y }); break;
				case 'B': DC->enemies.push_back(std::make_unique<ScribbleBug>(x, 0, DC->world_w, y)); break;
				case 'E': DC->enemies.push_back(std::make_unique<EraserMonster>(x, 0, DC->world_w, y)); break;
				case 'P': DC->enemies.push_back(std::make_unique<PaperPlane>(x + CELL / 2, y + CELL / 2)); break;
				default:
					if(ch >= '1' && ch <= '9') {        // 提示的位置：文字中心 = 這一格的中心
						hint_spots.push_back({ ch - '0', x + CELL / 2, y + CELL / 2 });
						break;
					}
					if(!warned.count(ch)) {             // 不認得的字元：每種只警告一次，當成空地
						std::fprintf(stderr, "[stage%d.txt] unknown map character '%c' - treated as empty\n", number, ch);
						warned.insert(ch);
					}
			}
		}
	}
}

void Level::build_gates() {
	DataCenter *DC = DataCenter::get_instance();
	const int rows = static_cast<int>(map.size());
	// 1. 把相連的 Y 分成一組一組（洪水填色法：從一格出發，上下左右相連的都塗成同一個編號）
	//    同一組 = 同一扇門（可能是好幾個矩形組成的 L 形）
	std::vector<std::vector<int>> group(rows, std::vector<int>(map_cols, -1));
	int groups = 0;
	for(int r = 0; r < rows; ++r)
		for(int c = 0; c < map_cols; ++c) {
			if(map_at(c, r) != 'Y' || group[r][c] >= 0) continue;
			std::vector<std::pair<int, int>> todo = { { c, r } };
			group[r][c] = groups;
			while(!todo.empty()) {
				const auto [cc, rr] = todo.back();
				todo.pop_back();
				const int dc[] = { 1, -1, 0, 0 }, dr[] = { 0, 0, 1, -1 };
				for(int k = 0; k < 4; ++k) {
					const int nc = cc + dc[k], nr = rr + dr[k];
					if(map_at(nc, nr) == 'Y' && group[nr][nc] < 0) { group[nr][nc] = groups; todo.push_back({ nc, nr }); }
				}
			}
			++groups;
		}
	// 2. 每一組各自合併成矩形，做成 Gate（同一組的矩形拿到同一個編號，開關一按一起打開）
	for(int g = 0; g < groups; ++g)
		merge_cells([&](int c, int r) { return group[r][c] == g; }, [DC, g](int c, int r, int w, int h) {
			DC->terrain.push_back(std::make_unique<Gate>(c * CELL, r * CELL, (c + w) * CELL, (r + h) * CELL, g));
		});
	// 3. 開關：控制「離它最近的那一扇門」。地圖上不用另外寫「誰開誰」，放近一點就好
	for(int r = 0; r < rows; ++r)
		for(int c = 0; c < map_cols; ++c) {
			if(map_at(c, r) != 'T') continue;
			int best = -1, bc = c, br = r;
			long best_d = 0;
			for(int rr = 0; rr < rows; ++rr)
				for(int cc = 0; cc < map_cols; ++cc) {
					if(group[rr][cc] < 0) continue;
					const long d = static_cast<long>(cc - c) * (cc - c) + static_cast<long>(rr - r) * (rr - r);
					if(best < 0 || d < best_d) { best = group[rr][cc]; best_d = d; bc = cc; br = rr; }
				}
			if(best < 0) std::fprintf(stderr, "[stage%d.txt] switch T at (%d, %d) has no gate Y to open\n", number, c, r);
			DC->terrain.push_back(std::make_unique<Switch>(c * CELL, r * CELL, (c + 1) * CELL, (r + 1) * CELL, best,
				bc * CELL + CELL / 2, br * CELL + CELL / 2));
		}
}

void Level::erase_floor() {
	DataCenter *DC = DataCenter::get_instance();
	floor_erased = true;
	// 1. 碰撞：拿掉所有 % 做成的方塊（主角站在上面的話就會掉下去 → 跟一般的坑一樣扣 1 血回檢查點）
	for(auto &t : DC->terrain)
		if(t->erasable()) t->remove();
	// 2. 外觀：地圖上的 % 換成 ~（紙破了、看到桌面），draw_map 就會畫成坑。最上面那一格噴碎紙
	for(int r = 0; r < static_cast<int>(map.size()); ++r)
		for(int c = 0; c < static_cast<int>(map[r].size()); ++c) {
			if(map[r][c] != '%') continue;
			if(map_at(c, r - 1) != '%') Burst::rubble(c * CELL, r * CELL, (c + 1) * CELL, r * CELL + 20);
			map[r][c] = '~';
		}
	Sfx::play(Sfx::Id::FLOOR_TEAR);
	Juice::shake(13);
	Juice::hitstop(5);
}

void Level::use_station() {
	if(touching >= 0 && stations[touching].uses > 0) --stations[touching].uses;
}

void Level::start() {
	DataCenter *DC = DataCenter::get_instance();
	const bool has_map = !map.empty();

	// 0. 世界大小：有字元地圖就照地圖，沒有就是預設的 3200 × 600
	DC->world_w = has_map ? map_cols * CELL : DEFAULT_WIDTH;
	DC->world_h = has_map ? map.size() * CELL : DC->window_height;
	boss_id = -1;

	// 1. 沒有字元地圖時才自動產生地面：從 0 到世界寬度，把每個坑挖掉，剩下的每一段各是一個地面方塊
	//    先把坑照左邊界排好，再從左往右掃：cursor 是「還沒處理到的地方」
	if(!has_map) {
		std::vector<std::pair<double, double>> pits;
		for(const Spawn &s : shapes)
			if(s.type == "PIT") pits.push_back({ s.args[0], s.args[1] });
		std::sort(pits.begin(), pits.end());
		double cursor = 0;
		for(const auto &[x1, x2] : pits) {
			if(x1 > cursor)   // cursor 到坑的左邊界之間是地面
				DC->terrain.push_back(std::make_unique<Block>(cursor, GROUND_Y, x1, GROUND_BOTTOM, Block::Style::GROUND));
			cursor = std::max(cursor, x2);   // 跳過這個坑（兩個坑重疊也不會出錯）
		}
		if(cursor < DC->world_w)
			DC->terrain.push_back(std::make_unique<Block>(cursor, GROUND_Y, DC->world_w, GROUND_BOTTOM, Block::Style::GROUND));
	}

	// 2. 關鍵字寫的方塊和平台（有字元地圖時也可以再加）
	for(const Spawn &s : shapes) {
		const std::vector<double> &a = s.args;
		if(s.type == "BLOCK")
			DC->terrain.push_back(std::make_unique<Block>(a[0], a[1], a[0] + a[2], a[1] + a[3]));
		else if(s.type == "LEDGE")
			DC->terrain.push_back(std::make_unique<Ledge>(a[0], a[1], a[2]));
	}

	// 3. 字元地圖：方塊、平台、起點、終點、敵人、換裝站
	stations.clear();
	for(double x : station_xs) stations.push_back({ x, -1e9 });
	if(has_map) build_map();

	// 4. 關鍵字寫的敵人：一定要在地形之後，因為敵人出生時要找腳下的表面站上去
	//    小工廠：看種類字串，決定要 new 哪一個子類別。存進清單的都是父類別 Enemy（多型）
	for(const Spawn &s : spawns) {
		const std::vector<double> &a = s.args;
		if(s.type == "BUG")
			DC->enemies.push_back(std::make_unique<ScribbleBug>(a[0], a[1], a[2]));
		else if(s.type == "ERASER")
			DC->enemies.push_back(std::make_unique<EraserMonster>(a[0], a[1], a[2]));
		else if(s.type == "PLANE")
			DC->enemies.push_back(std::make_unique<PaperPlane>(a[0]));
		else if(s.type == "BOSS") {
			auto boss = std::make_unique<RedPenBoss>(a[0], a[1]);
			boss_id = boss->get_id();   // 記編號：之後要問牠批改地板的進度
			DC->enemies.push_back(std::move(boss));
			boss_fight = true;
		}
	}
	// Boss 房的換裝站只能用一次（12/21）：打到一半換體型是一張王牌，不能一直換
	if(boss_fight) for(Station &st : stations) st.uses = 1;
	// 4a. 鏡頭縮放：一般關卡拉遠，看得到前面的地形；Boss 房剛好一個畫面大，維持原本大小
	//     （要在下面 snap_camera 之前設好：鏡頭的位置是用「看得到多大」算的）
	DC->zoom = boss_fight ? 1.0 : LEVEL_ZOOM;

	// 4b. 提示：地圖上有數字、關卡檔卻沒寫內容（或反過來），印警告方便找錯
	for(const HintSpot &h : hint_spots)
		if(!hint_text.count(h.n))
			std::fprintf(stderr, "[stage%d.txt] map has hint %d but no 'HINT %d ...' line\n", number, h.n, h.n);
	for(const auto &[n, text] : hint_text) {
		bool used = false;
		for(const HintSpot &h : hint_spots) used = used || (h.n == n);
		if(!used) std::fprintf(stderr, "[stage%d.txt] 'HINT %d' is not placed on the map\n", number, n);
	}

	// 4c. 考卷主題：題目和紅筆批改
	if(theme == "exam" || theme == "redexam") build_exam();

	// 5. 起點、終點：站到「從那一格往下找到的第一個表面」上。起點也是第一個檢查點
	checkpoint_x = start_x;
	checkpoint_y = Terrain::surface_below(start_x, start_from_y);
	goal_y = Terrain::surface_below(goal_x, goal_from_y);
	for(Station &st : stations) st.feet = Terrain::surface_below(st.x, st.from_y);   // 換裝站也站到地上
	touching = -1;
	clock = 0;
	boss_down = 0;
	floor_mark = -1;
	floor_erased = false;
	if(DC->player) DC->player->place_at(checkpoint_x, checkpoint_y);

	// 鏡頭直接跳到目標位置，不要從上一次的位置慢慢滑過來
	snap_camera();
}

void Level::snap_camera() {
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player || !DC->player->shape) return;
	DC->camera_x = camera_target_x();
	DC->camera_y = camera_target_y();
}

// 鏡頭的目標：讓主角落在畫面中央，但不能露出世界外面
double Level::camera_target_x() const {
	DataCenter *DC = DataCenter::get_instance();
	// 世界比畫面還窄（例如 800 寬的 Boss 房、全螢幕看得比較寬）：把世界放在畫面正中間，兩邊是空白的紙
	if(DC->world_w <= DC->view_w()) return (DC->world_w - DC->view_w()) / 2.0;
	const double max_cam = DC->world_w - DC->view_w();
	const double want = DC->player->shape->center_x() - DC->view_w() / 2.0;
	return std::max(0.0, std::min(want, max_cam));
}

double Level::camera_target_y() const {
	DataCenter *DC = DataCenter::get_instance();
	// 世界比看得到的範圍還矮（拉遠之後可能發生）：讓世界的底部對齊畫面底部，上面多出來的是空白的紙
	if(DC->world_h <= DC->view_h()) return DC->world_h - DC->view_h();
	const double max_cam = DC->world_h - DC->view_h();
	const double want = DC->player->shape->center_y() - DC->view_h() / 2.0;
	return std::max(0.0, std::min(want, max_cam));
}

void Level::update() {
	++clock;
	update_camera();
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player) return;
	const Player &p = *DC->player;

	// Boss 房：場上沒有活著的敵人了 = Boss 被打倒，開始倒數，時間到 reached_goal() 就會回傳 true
	if(boss_fight) {
		bool any_alive = false;
		for(auto &e : DC->enemies) any_alive = any_alive || e->is_alive();
		if(!any_alive && ++boss_down == STAMP_SLAM) {
			// 印章砸到紙上的那一刻：「碰」一聲、畫面震
			Sfx::play(Sfx::Id::STAMP);
			Juice::shake(10);
		}
		// 批改地板（12/21）：問 Boss 改到哪了，改完就真的把 % 地板拿掉。
		// static_cast 是安全的：這個編號是 start() 裡 new RedPenBoss 時記下來的，一定是 RedPenBoss
		if(!floor_erased) {
			floor_mark = -1;
			for(auto &e : DC->enemies)
				if(e->get_id() == boss_id && e->is_alive() && !static_cast<const RedPenBoss &>(*e).is_defeated())
					floor_mark = static_cast<const RedPenBoss &>(*e).floor_mark();
			if(floor_mark >= 1) erase_floor();
		}
	}

	// 紅筆批改：主角走近、還沒開始寫的，從這一幀開始寫
	const double px = p.center_x(), py = p.shape->center_y();
	for(RedMark &m : marks)
		if(m.start < 0 && std::fabs(px - m.x) < MARK_NEAR_X && std::fabs(py - m.y) < MARK_NEAR_Y)
			m.start = clock;

	// 換裝站：每幀重新找「主角站在哪一座上」，只記編號（stations 這一關內不會增減，編號一直有效）
	touching = -1;
	for(int i = 0; i < static_cast<int>(stations.size()); ++i) {
		const Station &st = stations[i];
		if(st.uses == 0) continue;   // 用完了：站上去也不能換
		const bool x_overlap = p.right() > st.x - STATION_HALF_W && p.left() < st.x + STATION_HALF_W;
		const bool y_near = p.bottom() <= st.feet + 2 && p.bottom() > st.feet - STATION_REACH;
		if(x_overlap && y_near) {
			touching = i;
			// 經過就是檢查點：之後掉坑會回到這座站
			checkpoint_x = st.x;
			checkpoint_y = st.feet;
			break;
		}
	}
}

void Level::update_camera() {
	DataCenter *DC = DataCenter::get_instance();
	// 平滑跟隨：每幀只移動「距離目標的一部分」，離越遠移越快，接近時自然減速。上下也是同一套
	DC->camera_x += (camera_target_x() - DC->camera_x) * CAMERA_FOLLOW;
	DC->camera_y += (camera_target_y() - DC->camera_y) * CAMERA_FOLLOW;
}

bool Level::player_fell() const {
	DataCenter *DC = DataCenter::get_instance();
	return DC->player && DC->player->top() > DC->world_h;   // 整個人都掉出世界底部了
}

bool Level::reached_goal() const {
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player) return false;
	// Boss 房沒有旗子：Boss 倒下 1.5 秒後就算過關（不直接判斷「Boss 死了沒」，是為了留時間給倒下的畫面）
	if(boss_fight) return boss_down >= BOSS_OUTRO;
	// 碰到旗子：旗子佔的範圍是旗桿左右一點、旗桿高度（140）再往上留一點
	const Player &p = *DC->player;
	return p.right() > goal_x - 10 && p.left() < goal_x + 60 &&
	       p.bottom() > goal_y - 160 && p.top() < goal_y;
}

void Level::draw_background() {
	DataCenter *DC = DataCenter::get_instance();
	const bool has_map = !map.empty();
	// 只畫「目前看得到的範圍」，世界再大也不會變慢
	const double left   = DC->camera_x;
	const double right  = DC->camera_x + DC->view_w();
	const double top    = DC->camera_y;
	const double bottom = DC->camera_y + DC->view_h();

	// 考卷：白紙、沒有橫線，上面印著題目、有紅筆批改
	if(theme == "exam" || theme == "redexam") {
		al_draw_filled_rectangle(left, top, right, bottom, exam_paper());
		draw_exam();
	} else {
		// 1. 筆記本紙
		al_draw_filled_rectangle(left, top, right, bottom, paper());

		// 2. 橫線：每隔 LINE_GAP 一條。從「看得到的範圍裡第一條」開始畫
		//    沒有字元地圖時只畫到地面；有的話整個世界都是筆記本紙
		const double line_end = has_map ? bottom : std::min(bottom, GROUND_Y);
		double y = std::max(FIRST_LINE_Y, std::ceil(top / LINE_GAP) * LINE_GAP);
		for(; y < line_end; y += LINE_GAP)
			al_draw_line(left, y, right, y, blue(), 1.5);

		// 3. 紅色邊線：在世界座標 MARGIN_X，鏡頭往右走就會跟著背景一起捲走
		if(MARGIN_X >= left && MARGIN_X <= right)
			al_draw_line(MARGIN_X, top, MARGIN_X, has_map ? bottom : GROUND_Y, red(), 2);
	}

	// 4. 坑（關鍵字格式）：紙破了一個洞，露出底下的桌面。地面本身由地面方塊自己畫
	for(const Spawn &s : shapes) {
		if(s.type != "PIT" || s.args[1] < left || s.args[0] > right) continue;   // 看不到的坑不用畫
		al_draw_filled_rectangle(s.args[0], GROUND_Y, s.args[1], bottom, desk());
	}
}

void Level::draw_map() {
	DataCenter *DC = DataCenter::get_instance();
	// 提示和虛線要疊在方塊上面，所以放在最後畫；放在 draw_map 裡，Game 就不用多呼叫一個函式
	if(map.empty()) { draw_stations(); draw_hints(); return; }
	// 只處理看得到的格子：左右、上下各多算一格，邊緣才不會漏畫
	const int c0 = std::max(0, static_cast<int>(DC->camera_x / CELL) - 1);
	const int c1 = std::min(map_cols, static_cast<int>((DC->camera_x + DC->view_w()) / CELL) + 2);
	const int r0 = std::max(0, static_cast<int>(DC->camera_y / CELL) - 1);
	const int r1 = std::min(static_cast<int>(map.size()), static_cast<int>((DC->camera_y + DC->view_h()) / CELL) + 2);

	// # 和 %（Boss 會劃掉的地板）長得一模一樣：被劃掉之前，玩家只看得到紅叉預告
	auto solid = [this](int c, int r) { const char ch = map_at(c, r); return ch == '#' || ch == '%'; };
	for(int r = r0; r < r1; ++r) {
		// 1. 斜線陰影：同一列連續的 # 一次畫完（斜線是全世界對齊的，接起來看不出格子）
		for(int c = c0; c < c1; ) {
			if(!solid(c, r)) { ++c; continue; }
			int w = 0;
			while(c + w < c1 && solid(c + w, r)) ++w;
			hatch_rect(c * CELL, r * CELL, (c + w) * CELL, (r + 1) * CELL);
			c += w;
		}
		// 2. 邊線：只有「旁邊不是方塊」的那一邊才畫。上緣是踩的地方，畫粗一點
		for(int c = c0; c < c1; ++c) {
			const char ch = map_at(c, r);
			const float x = c * CELL, y = r * CELL;
			if(ch == '~') {   // 裝飾用的坑：紙破了，看到桌面（沒有碰撞）
				al_draw_filled_rectangle(x, y, x + CELL, y + CELL, desk());
				continue;
			}
			if(!solid(c, r)) continue;
			if(!solid(c, r - 1)) al_draw_line(x, y, x + CELL, y, pencil(), 3);
			if(!solid(c, r + 1)) al_draw_line(x, y + CELL, x + CELL, y + CELL, pencil(), 2);
			if(!solid(c - 1, r)) al_draw_line(x, y, x, y + CELL, pencil(), 2);
			if(!solid(c + 1, r)) al_draw_line(x + CELL, y, x + CELL, y + CELL, pencil(), 2);
		}
	}
	draw_floor_marks();
	draw_stations();
	draw_hints();
}

void Level::draw_victory() {
	// Boss 打倒後：畫面中間蓋一個紅色的「100」印章（螢幕座標，Game 在 Render::screen() 之後呼叫）
	if(!boss_fight || boss_down <= 0) return;
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	// 砸下來：前 STAMP_SLAM 幀從 2.4 倍縮到 1 倍、從透明變清楚；之後停在 1 倍
	const float s = std::min(1.0f, static_cast<float>(boss_down) / STAMP_SLAM);
	const float scale = 2.4f - 1.4f * s * s;
	const float a = std::min(1.0f, 0.25f + s);
	ALLEGRO_TRANSFORM saved, t;
	al_copy_transform(&saved, al_get_current_transform());
	// 在「以印章中心為原點」的小座標系裡畫：先放大、轉 -12 度、再移到畫面中間，最後接上原本的螢幕變換
	al_identity_transform(&t);
	al_scale_transform(&t, scale, scale);
	al_rotate_transform(&t, -0.21f);
	al_translate_transform(&t, static_cast<float>(DC->window_width / 2.0), static_cast<float>(DC->window_height * 0.4));
	al_compose_transform(&t, &saved);
	al_use_transform(&t);
	const ALLEGRO_COLOR red = al_map_rgba_f(0.78f * a, 0.1f * a, 0.13f * a, a * 0.92f);   // 預乘 alpha
	// 先墊一張紙色的圓（蓋住後面的提示文字），再畫外面兩圈 + 中間的 100
	al_draw_filled_circle(0, 0, 112, al_map_rgba_f(0.98f * a * 0.9f, 0.97f * a * 0.9f, 0.94f * a * 0.9f, a * 0.9f));
	al_draw_circle(0, 0, 112, red, 8);
	al_draw_circle(0, 0, 97, red, 3);
	al_draw_line(-70, -30, -58, -46, red, 11);   // 1 的小勾
	al_draw_line(-58, -46, -58, 46, red, 13);    // 1
	al_draw_ellipse(-8, 0, 24, 44, red, 12);     // 0
	al_draw_ellipse(50, 0, 24, 44, red, 12);     // 0
	Text::draw(FC->courier_new[FontSize::SMALL], red, 0, 54, ALLEGRO_ALIGN_CENTRE, "EXCELLENT!");
	// 蓋章的墨水不會蓋得很均勻：撒幾個紙色的小點當「沒沾到墨水」的地方
	for(int i = 0; i < 26; ++i) {
		const float ang = i * 2.4f, rad = 30 + (i * 37) % 80;
		al_draw_filled_circle(std::cos(ang) * rad, std::sin(ang) * rad, 2.0f + (i % 3), al_map_rgba_f(0.98f * a, 0.97f * a, 0.94f * a, a));
	}
	al_use_transform(&saved);
}

void Level::draw_floor_marks() {
	if(floor_mark <= 0 || floor_erased) return;
	// 最上面那一層 % 地板，從左到右一格一格打叉：進度 floor_mark 分給每一格，前一格寫完才換下一格
	std::vector<std::pair<int, int>> cells;
	for(int c = 0; c < map_cols; ++c)
		for(int r = 0; r < static_cast<int>(map.size()); ++r)
			if(map_at(c, r) == '%' && map_at(c, r - 1) != '%') cells.push_back({ c, r });
	const int n = static_cast<int>(cells.size());
	// 危險區：要被劃掉的地板上緣一層淡紅色，一閃一閃，越接近改完越紅
	const float pulse = 0.5f + 0.5f * std::sin(clock * 0.3f);
	const float a = static_cast<float>(0.15 + 0.25 * floor_mark) * (0.6f + 0.4f * pulse);
	for(const auto &[c, r] : cells)
		al_draw_filled_rectangle(c * CELL, r * CELL - 6, (c + 1) * CELL, r * CELL + 18, al_map_rgba_f(0.9f * a, 0.15f * a, 0.15f * a, a));
	// 紅叉畫在地板表面上（下半截壓在地板線上），玩家站的高度一眼就看得到
	for(int i = 0; i < n; ++i) {
		const float t = std::max(0.0f, std::min(1.0f, static_cast<float>(floor_mark * n - i)));
		if(t > 0) RedPen::cross(cells[i].first * CELL + CELL / 2, cells[i].second * CELL - 8, 17, t);
	}
}

void Level::draw_stations() {
	FontCenter *FC = FontCenter::get_instance();
	for(int i = 0; i < static_cast<int>(stations.size()); ++i) {
		const Station &st = stations[i];
		const float l = st.x - STATION_HALF_W, r = st.x + STATION_HALF_W;
		const float b = st.feet, t = st.feet - STATION_H;
		const bool on = (i == touching);
		if(st.uses == 0) {
			// 用完了：灰色的、被擦得只剩一小塊的橡皮擦
			al_draw_filled_rounded_rectangle(l + 20, t + 10, r - 20, b, 6, 6, al_map_rgb(205, 200, 200));
			al_draw_rounded_rectangle(l + 20, t + 10, r - 20, b, 6, 6, al_map_rgb(150, 150, 150), 2);
			Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(150, 150, 150), st.x, t - 22, ALLEGRO_ALIGN_CENTRE, "USED");
			continue;
		}

		// 1. 站著的時候，底下的紙發出淡淡的粉紅光（三層越來越大、越來越淡的圓角矩形）
		if(on)
			for(int k = 3; k >= 1; --k) {
				const float a = 0.10f;
				al_draw_filled_rounded_rectangle(l - k * 8, t - k * 8, r + k * 8, b + 2, 14, 14,
					al_map_rgba_f(0.95f * a, 0.55f * a, 0.62f * a, a));   // 預乘 alpha
			}
		// 2. 橡皮擦本體：粉紅色圓角矩形，底下一條深一點的邊（看起來有厚度）
		al_draw_filled_rounded_rectangle(l, t, r, b, 7, 7, al_map_rgb(244, 160, 172));
		al_draw_filled_rounded_rectangle(l, b - 7, r, b, 7, 7, al_map_rgb(214, 124, 138));
		al_draw_rounded_rectangle(l, t, r, b, 7, 7, pencil(), 2);
		// 3. 紙套：中間一圈藍色的紙，上面印著 REDRAW
		const float sl = st.x - 30, sr = st.x + 30;
		al_draw_filled_rectangle(sl, t - 2, sr, b + 1, al_map_rgb(96, 142, 205));
		al_draw_rectangle(sl, t - 2, sr, b + 1, pencil(), 2);
		Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(255, 255, 255),
			st.x, t + 8, ALLEGRO_ALIGN_CENTRE, "REDRAW");
		// 4. 擦過的痕跡：右邊幾顆橡皮屑
		for(int k = 0; k < 4; ++k)
			al_draw_filled_circle(r + 6 + k * 7, b - 2 - (k % 2) * 3, 2.2f, al_map_rgb(214, 124, 138));
		// 5. 只能用一次的站（Boss 房）：上面寫 ONCE
		if(st.uses > 0)
			Text::draw(FC->courier_new[FontSize::SMALL], al_map_rgb(200, 90, 110), st.x, t - 22, ALLEGRO_ALIGN_CENTRE, "ONCE");
	}
}

void Level::draw_station_prompt() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	if(touching < 0 || !DC->player) return;
	// 提示浮在主角頭上，上下輕輕晃動（用關卡時鐘，暫停時也會停）
	const float x = DC->player->center_x();
	const float y = DC->player->top() - 46 + std::sin(clock * 0.1) * 3;
	// 三段排成一行：「Press」＋ 鍵帽 E ＋「to redraw」。先量好每段多寬，再從左邊開始依序畫
	ALLEGRO_FONT *font = FC->caviar_dreams[FontSize::MEDIUM];
	const float key_w = 24, gap = 6;
	const float w1 = al_get_text_width(font, "Press"), w2 = al_get_text_width(font, "to redraw");
	float cx = x - (w1 + gap + key_w + gap + w2) / 2;
	Sketch::text(font, hint_ink(), cx, y, ALLEGRO_ALIGN_LEFT, "Press");
	cx += w1 + gap;
	// 鍵帽：一個白色小方框，裡面寫 E
	const float kx = cx;
	al_draw_filled_rounded_rectangle(kx, y + 1, kx + key_w, y + 27, 4, 4, al_map_rgb(255, 255, 255));
	al_draw_rounded_rectangle(kx, y + 1, kx + key_w, y + 27, 4, 4, pencil(), 2);
	cx += key_w + gap;
	Sketch::text(font, hint_ink(), cx, y, ALLEGRO_ALIGN_LEFT, "to redraw");
	Text::draw(font, pencil(), kx + key_w / 2, y + 1, ALLEGRO_ALIGN_CENTRE, "E");
}

void Level::draw_goal() {
	if(boss_fight) return;   // Boss 房沒有終點旗子
	FontCenter *FC = FontCenter::get_instance();
	// 鉛筆畫的旗子：旗桿 + 三角旗 + 旗面斜線
	const float x = goal_x, ground = goal_y, top = goal_y - 140;
	Sketch::line(x, ground, x, top);
	Sketch::line(x, top, x + 60, top + 22);
	Sketch::line(x + 60, top + 22, x, top + 44);
	for(float i = 8; i < 44; i += 8)   // 旗面：越往右越短的斜線，像鉛筆塗的
		Sketch::line(x + 3, top + i, x + 3 + 55 * (1 - std::fabs(i - 22) / 22), top + i - 4);
	Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], pencil(),
		x, ground + 10, ALLEGRO_ALIGN_CENTRE, "GOAL");
}

void Level::draw_title() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	if(title.empty()) return;
	Sketch::text(FC->courier_new[FontSize::MEDIUM], pencil(),
		DC->window_width - 20, 20, ALLEGRO_ALIGN_RIGHT, title.c_str());
}

void Level::build_exam() {
	DataCenter *DC = DataCenter::get_instance();
	ALLEGRO_FONT *font = FontCenter::get_instance()->caviar_dreams[FontSize::MEDIUM];
	const bool red = (theme == "redexam");
	const bool has_map = !map.empty();

	// 先算出每一段提示文字佔的矩形（四邊再多留 HINT_CLEAR）。
	// 為什麼在這裡算、不在 draw 的時候才檢查？提示和題目都不會動，開關卡時算一次就夠了；
	// 而且紅筆批改是跟著題目走的，如果畫的時候才把題目藏起來，紅筆記號就會孤零零地出現在空白處
	struct Box { double l, t, r, b; };
	std::vector<Box> hint_boxes;
	for(const HintSpot &h : hint_spots) {
		auto it = hint_text.find(h.n);
		if(it == hint_text.end()) continue;
		const std::vector<std::string> lines = split_hint(it->second);
		double w = 0;
		for(const std::string &l : lines) w = std::max(w, static_cast<double>(al_get_text_width(font, l.c_str())));
		const double top = h.y - lines.size() * HINT_LINE_H / 2 - HINT_LIFT;   // 跟 draw_hints() 一樣的算法
		hint_boxes.push_back({ h.x - w / 2 - HINT_CLEAR, top - HINT_CLEAR,
		                       h.x + w / 2 + HINT_CLEAR, top + lines.size() * HINT_LINE_H + HINT_CLEAR });
	}

	// 題目排成格子：左右每隔 540，上下在一般關卡印兩排（地面以上），有地圖就每隔 300 一排
	std::vector<double> ys;
	if(has_map) for(double y = 160; y < DC->world_h - 150; y += 300) ys.push_back(y);
	else        ys = { 150, 320 };
	// Boss 房：卷頭和分數照樣有，但不印題目，Boss 和彈幕才看得清楚
	if(boss_fight) ys.clear();
	int k = 0;   // 真的印出來的題數：跳過的位置不佔號碼，題號才會 1、2、3 連續下去，像真的考卷
	for(double y : ys) {
		for(double x = 160; x < DC->world_w - 320; x += 540) {
			const std::string text = std::to_string(k + 1) + ". " + PROBLEMS[k % PROBLEM_COUNT];
			// 這一題（連同紅筆批改）佔的範圍：題目文字可能比作答線長，取比較寬的那個
			double right = x + std::max(PROBLEM_W, static_cast<double>(al_get_text_width(font, text.c_str())));
			if(red) right = std::max(right, x + MARK_RIGHT);
			bool blocked = false;
			for(const Box &b : hint_boxes)   // 兩個矩形重疊 = 左右有交集「而且」上下也有交集
				if(x < b.r && right > b.l && y < b.b && y + PROBLEM_H > b.t) { blocked = true; break; }
			if(blocked) continue;   // 這個位置讓給提示，題目和它的紅筆都不放

			problems.push_back({ x, y, text });
			if(red) {
				// 被改爆的考卷：每三題錯兩題（打叉、扣 5 分），第三題對了（畫圈）
				if(k % 3 == 2) marks.push_back({ 'O', x + 360, y + 10, 24, "" });
				else           marks.push_back({ 'X', x + 360, y + 10, 20, "-5" });
			}
			++k;
		}
	}
	// 卷頭的分數：一個大紅圈，圈完在裡面寫上 32 分。位置要對準「Score:」後面那條底線，
	// 所以用字型量出「Score: 」有多寬（不同字型寬度不同，寫死數字很容易對不準）
	if(red) {
		const double w = al_get_text_width(font, "Score: ");
		marks.push_back({ 'O', HEADER_SCORE_X + w + 26, HEADER_Y2 - 2, 30, "32" });
	}
}

void Level::draw_exam() {
	DataCenter *DC = DataCenter::get_instance();
	FontCenter *FC = FontCenter::get_instance();
	const double left = DC->camera_x - 400, right = DC->camera_x + DC->view_w();   // 題目往右延伸，左邊多看一點
	const double top = DC->camera_y - 100, bottom = DC->camera_y + DC->view_h();

	// 卷頭：只在世界的左上角。左上角留給炭粉條和血量，所以從 x = 240 開始
	if(left < 800 && top < 120) {
		Text::draw(FC->caviar_dreams[FontSize::LARGE], printed(), HEADER_X, 12, 0, "MATH TEST");
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], printed(), HEADER_X, HEADER_Y2, 0, "Name: __________");
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], printed(), HEADER_SCORE_X, HEADER_Y2, 0, "Score: ____");
	}
	// 題目和作答線：只畫看得到的
	for(const Problem &p : problems) {
		if(p.x > right || p.x < left || p.y > bottom || p.y < top) continue;
		Text::draw(FC->caviar_dreams[FontSize::MEDIUM], printed(), p.x, p.y, 0, p.text.c_str());
		al_draw_line(p.x + 20, p.y + 46, p.x + 300, p.y + 46, al_map_rgb(195, 195, 195), 1.5);
	}
	// 紅筆批改：還沒開始的不畫；開始了就依「過了幾幀」算出進度 t
	for(const RedMark &m : marks) {
		if(m.start < 0) continue;
		const int age = clock - m.start;   // 用關卡時鐘：暫停時不會繼續寫
		const int frames = (m.type == 'X') ? CROSS_FRAMES : CIRCLE_FRAMES;
		const float t = std::min(1.0f, static_cast<float>(age) / frames);
		if(m.type == 'X') RedPen::cross(m.x, m.y + 15, m.size, t);
		else              RedPen::circle(m.x, m.y + 15, m.size, t);
		// 寫完之後，旁邊的分數慢慢浮現（預乘 alpha：rgb 也要乘上 a）
		if(t >= 1 && !m.note.empty()) {
			const float a = std::min(1.0f, static_cast<float>(age - frames) / NOTE_FADE);
			ALLEGRO_COLOR c = RedPen::color();
			c.r *= a; c.g *= a; c.b *= a; c.a = a;
			const float nx = (m.type == 'X') ? m.x + m.size + 30 : m.x;   // 叉叉：寫在旁邊；圈圈：寫在裡面
			Text::draw(FC->caviar_dreams[FontSize::MEDIUM], c, nx, m.y + 15 - 14, ALLEGRO_ALIGN_CENTRE, m.note.c_str());
		}
	}
}

void Level::draw_hints() {
	FontCenter *FC = FontCenter::get_instance();
	// 虛線：每 14 px 畫 9 px，像用鉛筆點出來的「畫在這裡」
	for(const Guide &g : guides)
		for(double x = g.x1 + 4; x < g.x2 - 4; x += 14)
			al_draw_line(x, g.y, std::min(x + 9, g.x2 - 4), g.y, al_map_rgb(70, 140, 120), 3);
	// 提示文字：| 拆成好幾行，整段以那一格的中心為中心
	for(const HintSpot &h : hint_spots) {
		auto it = hint_text.find(h.n);
		if(it == hint_text.end()) continue;
		const std::vector<std::string> lines = split_hint(it->second);
		double y = h.y - lines.size() * HINT_LINE_H / 2 - HINT_LIFT;   // 整段稍微往上提：字的底下不要貼著地形
		for(const std::string &l : lines) {
			Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], hint_ink(), h.x, y, ALLEGRO_ALIGN_CENTRE, l.c_str());
			y += HINT_LINE_H;
		}
	}
}