#ifndef SHAPECLASSIFIER_H_INCLUDED
#define SHAPECLASSIFIER_H_INCLUDED

#include "Doodle.h"

// 塗鴉的類型：決定主角的動畫和能力
enum class DoodleType { TALL, LONG, BALL, COMPLEX, NORMAL };

// 關卡中畫的「一筆」被辨識成什麼
enum class StrokeShape { PLATFORM, WALL, BALL, SPRING, NONE };

// 每種類型的能力值
struct DoodleTraits {
	const char *name;         // 顯示在畫面上的名字（模板字型不支援中文，用英文）
	const char *desc;         // 一句話說明
	double move_speed;        // 每幀水平移動幾 px
	double jump_speed;        // 起跳速度
	int    hp_max;            // 血量上限
	int    bullet_damage;     // 每發墨水彈的傷害
};

/**
 * 規則式的形狀辨識：從筆畫擷取幾何特徵（長寬比、筆畫數、是否封閉），再依規則分類。
 * 不用機器學習，也不用外部函式庫。
 */
class ShapeClassifier
{
public:
	static DoodleType classify(const Strokes &strokes);
	static const DoodleTraits &traits_of(DoodleType type);
	
	// 單一筆畫的辨識：直度、橫或直、是否封閉、轉折次數
	static StrokeShape classify_stroke(const std::vector<Point> &stroke);
	static const char *stroke_shape_name(StrokeShape shape);
};

#endif
