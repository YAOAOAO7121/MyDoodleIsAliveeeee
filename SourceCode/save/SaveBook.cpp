#include "SaveBook.h"
#include "../doodle/Paint.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

void SaveBook::load(const std::string &path) {
	for(auto &s : slots) s.reset();
	stages_unlocked = 1;
	std::ifstream in(path);
	if(!in.is_open()) return;   // 還沒有存檔：空的儲存簿

	std::string line;
	int slot = -1;          // 現在正在讀哪一格（-1 = 不在任何一格裡）
	int strokes_left = 0;   // 這一格還有幾筆沒讀
	double w = 0, h = 0;
	Strokes strokes;
	std::vector<int> colors;

	// 一格讀完（筆數讀滿）就把它做成 Doodle 放進去
	auto finish_slot = [&]() {
		if(slot >= 0 && slot < SLOTS && !strokes.empty())
			slots[slot] = std::make_shared<Doodle>(strokes, static_cast<int>(w), static_cast<int>(h), colors);
		slot = -1;
		strokes.clear();
		colors.clear();
	};

	while(std::getline(in, line)) {
		std::istringstream ss(line);
		std::string key;
		if(!(ss >> key)) continue;
		if(key == "PAINTS") {
			int n = 0;
			if(ss >> n) Paint::set_unlocked(n);
		} else if(key == "STAGES") {
			int n = 1;
			if(ss >> n && n > 1) stages_unlocked = n;
		} else if(key == "SLOT") {
			finish_slot();
			int n = 0;
			if(ss >> slot >> w >> h >> n && n > 0) strokes_left = n;
			else { slot = -1; strokes_left = 0; }
		} else if(key == "S" && slot >= 0 && strokes_left > 0) {
			int color = 0, count = 0;
			if(!(ss >> color >> count) || count <= 0) { slot = -1; continue; }   // 這一格壞了，整格跳過
			std::vector<Point> stroke;
			double x, y;
			while(static_cast<int>(stroke.size()) < count && ss >> x >> y) stroke.push_back(Point(x, y));
			if(static_cast<int>(stroke.size()) != count) { slot = -1; continue; }
			strokes.push_back(stroke);
			colors.push_back(color);
			if(--strokes_left == 0) finish_slot();
		}
		// 其他（DOODLEBOOK 版本行、看不懂的行）就跳過
	}
	finish_slot();
	// 舊的存檔沒有 STAGES 那一行：過第 n 關會解鎖第 n 號顏料，所以有 n 種顏料 = 至少能選到第 n+1 關
	unlock_stage(std::min(Paint::unlocked() + 1, Paint::COUNT));
}

bool SaveBook::save(const std::string &path) const {
	std::ofstream out(path);
	if(!out.is_open()) {
		std::fprintf(stderr, "[SaveBook] cannot write %s\n", path.c_str());
		return false;
	}
	out << "DOODLEBOOK 1\n";
	out << "PAINTS " << Paint::unlocked() << "\n";
	out << "STAGES " << stages_unlocked << "\n";
	out.setf(std::ios::fixed);
	out.precision(1);   // 小數點後 1 位就夠準了（點本來就是滑鼠座標），檔案也比較小
	for(int i = 0; i < SLOTS; ++i) {
		if(!slots[i]) continue;
		const Doodle &d = *slots[i];
		const Strokes &st = d.get_strokes();
		const std::vector<int> &cs = d.get_colors();
		out << "SLOT " << i << ' ' << d.get_width() << ' ' << d.get_height() << ' ' << st.size() << "\n";
		for(size_t s = 0; s < st.size(); ++s) {
			out << "S " << (s < cs.size() ? cs[s] : 0) << ' ' << st[s].size();
			for(const Point &p : st[s]) out << ' ' << p.x << ' ' << p.y;
			out << "\n";
		}
	}
	return static_cast<bool>(out);
}

int SaveBook::auto_add(std::shared_ptr<Doodle> d) {
	for(int i = 0; i < SLOTS; ++i)
		if(slots[i] == d) return i;   // 比的是「是不是同一隻」（指標相同），不是長得一不一樣
	int i = first_empty();
	if(i < 0) {
		// 滿了：第 0 格是最舊的（自動存一直從前面往後填），把它擠掉，後面的往前移一格
		for(int k = 0; k + 1 < SLOTS; ++k) slots[k] = std::move(slots[k + 1]);
		i = SLOTS - 1;
	}
	slots[i] = std::move(d);
	return i;
}

int SaveBook::first_empty() const {
	for(int i = 0; i < SLOTS; ++i)
		if(!slots[i]) return i;
	return -1;
}
