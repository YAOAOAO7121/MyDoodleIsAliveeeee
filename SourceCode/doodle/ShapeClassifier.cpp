#include "ShapeClassifier.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr double TALL_RATIO     = 1.5;   // 高 ≥ 寬 × 1.5 → 高瘦型
	constexpr double LONG_RATIO     = 1.5;   // 寬 ≥ 高 × 1.5 → 長條型
	constexpr double SQUARE_MIN     = 0.75;  // 長寬比在這個範圍內算「接近正方形」
	constexpr double SQUARE_MAX     = 1.33;
	constexpr double CLOSE_GAP      = 0.25;  // 一筆的頭尾距離 < 最長邊 × 0.25 → 算封閉
	constexpr double CLOSE_COVER    = 0.7;   // 封閉的那一筆要佔整張圖的 70% 以上大小，才算「整體是一顆球」
	constexpr int    COMPLEX_STROKES = 5;    // 筆畫數 ≥ 5 → 複雜型

	// 一組點的外框
	struct Box { double min_x, min_y, max_x, max_y; };

	Box bounding_box(const std::vector<Point> &pts, Box b) {
		for(const Point &p : pts) {
			b.min_x = std::min(b.min_x, p.x);  b.max_x = std::max(b.max_x, p.x);
			b.min_y = std::min(b.min_y, p.y);  b.max_y = std::max(b.max_y, p.y);
		}
		return b;
	}

	Box start_box(const Point &p) { return { p.x, p.y, p.x, p.y }; }

	// 一筆有沒有「畫回起點」：頭尾夠近，而且這一筆夠長（不然一個小點也會被當成封閉）
	bool is_closed(const std::vector<Point> &s, double longest_side) {
		if(s.size() < 10) return false;
		double length = 0;
		for(size_t i = 1; i < s.size(); ++i)
			length += Point::dist(s[i-1], s[i]);
		const double gap = Point::dist(s.front(), s.back());
		return gap < longest_side * CLOSE_GAP && length > longest_side * 1.5;
	}

	// ---- 單一筆畫用的特徵 ----
	constexpr double MIN_STROKE_LEN = 25.0;  // 比這短的一筆不辨識（只是點一下或手滑）
	constexpr double STRAIGHT       = 0.9;   // 直度 > 0.9 → 算直線
	constexpr int    SPRING_TURNS   = 3;     // 轉折 ≥ 3 次 → 鋸齒（彈簧）
	constexpr double TURN_MIN_MOVE  = 8.0;   // 同一個方向至少移動 8 px，才算「真的轉向」，忽略手抖

	double path_length(const std::vector<Point> &s) {
		double len = 0;
		for(size_t i = 1; i < s.size(); ++i)
			len += Point::dist(s[i-1], s[i]);
		return len;
	}

	// 沿著筆畫走，某一個軸（x 或 y）的移動方向「換邊」了幾次
	// get 是一個小函式，決定要看 x 還是 y，這樣同一段程式可以算兩個軸
	template <typename Getter>
	int count_turns(const std::vector<Point> &s, Getter get) {
		int turns = 0;
		int dir = 0;              // 目前的方向：1 往正、-1 往負、0 還不知道
		double anchor = get(s[0]);  // 從這裡開始累積移動量
		for(const Point &p : s) {
			const double moved = get(p) - anchor;
			if(std::fabs(moved) < TURN_MIN_MOVE) continue;    // 移動太少，可能只是手抖
			const int now_dir = (moved > 0) ? 1 : -1;
			if(dir != 0 && now_dir != dir) ++turns;           // 跟原本的方向相反 → 轉折一次
			dir = now_dir;
			anchor = get(p);                                  // 重新從這裡累積
		}
		return turns;
	}

	// 能力表：類型 → 能力值。順序要和 enum DoodleType 一樣
	const DoodleTraits TRAITS[] = {
		// name       desc                        speed jump  hp dmg
		{ "TALL",    "fast and jumps high",       5.0, 15.0, 4, 1 },
		{ "LONG",    "slow but steady",           3.5, 11.0, 6, 1 },
		{ "BALL",    "rolls around, very tough",  4.0, 12.0, 7, 1 },
		{ "COMPLEX", "shaky but hits hard",       4.0, 13.0, 4, 2 },
		{ "NORMAL",  "grows legs and walks",      4.0, 13.0, 5, 1 },
	};
}

DoodleType ShapeClassifier::classify(const Strokes &strokes) {
	// 1. 特徵擷取：外框、長寬比、筆畫數
	Box all = start_box(strokes[0][0]);
	for(const auto &s : strokes) all = bounding_box(s, all);
	const double w = std::max(1.0, all.max_x - all.min_x);
	const double h = std::max(1.0, all.max_y - all.min_y);
	const double ratio = h / w;                     // > 1 代表比較高
	const double longest = std::max(w, h);
	const int stroke_count = static_cast<int>(strokes.size());

	// 2. 依規則分類：由上往下，先符合的先算
	if(ratio >= TALL_RATIO)        return DoodleType::TALL;
	if(1.0 / ratio >= LONG_RATIO)  return DoodleType::LONG;

	if(ratio >= SQUARE_MIN && ratio <= SQUARE_MAX) {
		for(const auto &s : strokes) {
			if(!is_closed(s, longest)) continue;
			Box b = bounding_box(s, start_box(s[0]));
			// 封閉的那一筆本身就要夠大，畫一個小圓當眼睛不算「球」
			if(b.max_x - b.min_x >= w * CLOSE_COVER && b.max_y - b.min_y >= h * CLOSE_COVER)
				return DoodleType::BALL;
		}
	}

	if(stroke_count >= COMPLEX_STROKES) return DoodleType::COMPLEX;
	return DoodleType::NORMAL;
}

const DoodleTraits &ShapeClassifier::traits_of(DoodleType type) {
	return TRAITS[static_cast<int>(type)];
}


StrokeShape ShapeClassifier::classify_stroke(const std::vector<Point> &s) {
	// 1. 特徵擷取
	if(s.size() < 2) return StrokeShape::NONE;
	const double length = path_length(s);
	if(length < MIN_STROKE_LEN) return StrokeShape::NONE;

	Box b = bounding_box(s, start_box(s[0]));
	const double w = b.max_x - b.min_x;
	const double h = b.max_y - b.min_y;
	const double longest = std::max(w, h);
	// 直度 = 頭尾距離 ÷ 總長度：完全直的線 = 1，越彎越接近 0
	const double straightness = Point::dist(s.front(), s.back()) / length;
	const int turns = std::max(count_turns(s, [](const Point &p) { return p.x; }),
	                           count_turns(s, [](const Point &p) { return p.y; }));

	// 2. 依規則分類：由上往下，先符合的先算
	if(is_closed(s, longest))        return StrokeShape::BALL;
	if(straightness > STRAIGHT)      return (w >= h) ? StrokeShape::PLATFORM : StrokeShape::WALL;
	if(turns >= SPRING_TURNS)        return StrokeShape::SPRING;
	return StrokeShape::NONE;
}

const char *ShapeClassifier::stroke_shape_name(StrokeShape shape) {
	switch(shape) {
		case StrokeShape::PLATFORM: return "PLATFORM!";
		case StrokeShape::WALL:     return "WALL!";
		case StrokeShape::BALL:     return "BALL!";
		case StrokeShape::SPRING:   return "SPRING!";
		case StrokeShape::NONE:     break;
	}
	return "???";
}