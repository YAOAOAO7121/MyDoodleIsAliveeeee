#include "FieldDrawer.h"
#include "Doodle.h"
#include "Sketch.h"
#include "ShapeClassifier.h"
#include "../data/DataCenter.h"
#include "../data/FontCenter.h"
#include "../player/Player.h"
#include <algorithm>
#include "../drawn/DrawnPlatform.h"
#include "../drawn/DrawnWall.h"
#include "../drawn/DrawnSpring.h"
#include "../drawn/DrawnBall.h"
#include "../audio/Sfx.h"

namespace {
	constexpr double COST_PER_PX  = 0.10;   // 關卡中畫 1 px 花多少炭粉（200 px 的平台 = 20，600 px 的長橋 = 60：滿格 100 畫得起一座，但不能連畫）
	constexpr int    LABEL_FRAMES = 60;     // 辨識文字顯示 1 秒
	constexpr size_t MAX_DRAWN    = 5;      // 場上最多同時存在幾個畫出來的物件
}

// 工廠函式：依辨識結果「製造」對應的物件；看不懂就回傳空的
// 好處：要新增一種畫出來的東西，只要在這裡多一行 (By Claude)
std::unique_ptr<DrawnObject> FieldDrawer::make_drawn(StrokeShape shape, const std::vector<Point> &stroke) {
	DataCenter *DC = DataCenter::get_instance();
	switch(shape) {
		case StrokeShape::PLATFORM: return std::make_unique<DrawnPlatform>(stroke);
		case StrokeShape::WALL:     return std::make_unique<DrawnWall>(stroke);
		case StrokeShape::SPRING:   return std::make_unique<DrawnSpring>(stroke);
		case StrokeShape::BALL:     return std::make_unique<DrawnBall>(stroke, DC->player->center_x());
		case StrokeShape::NONE:     break;
	}
	return nullptr;
}

void FieldDrawer::update() {
	DataCenter *DC = DataCenter::get_instance();

	// 螢幕座標 → 世界座標：鏡頭會左右、上下捲動，所以 x、y 都要加上鏡頭位置
	const Point pen(DC->mouse_wx(), DC->mouse_wy());   // 滑鼠在世界中的位置（12/16：鏡頭會縮放，交給 DataCenter 算）

	// 付費方式：從主角的炭粉扣。lambda 把「怎麼付錢」包起來交給 recorder，recorder 不用認識 Player
	auto pay = [DC](double length) { return DC->player->spend_charcoal(length * COST_PER_PX); };

	// 禁畫區（12/21）：筆伸進去的那幾幀，禁畫區亮紅框，玩家馬上知道「這裡不行」
	if(recorder.is_drawing())
		if(Terrain *zone = Terrain::no_draw_at(pen.x, pen.y)) zone->warn();

	if(recorder.update(pen, DC->mouse_state[1], DC->prev_mouse_state[1], pay)) {
		std::vector<Point> stroke = recorder.take();

		// 禁畫區：這一筆只要有一個點碰到，整筆作廢、炭粉全部退還（不是玩家的錯，是規則不允許）
		Terrain *zone = nullptr;
		for(const Point &p : stroke)
			if((zone = Terrain::no_draw_at(p.x, p.y))) break;
		if(zone) {
			double length = StrokeRecorder::START_COST;   // 起筆費也退
			for(size_t i = 1; i < stroke.size(); ++i) length += Point::dist(stroke[i - 1], stroke[i]);
			DC->player->refill_charcoal(length * COST_PER_PX);
			zone->warn();
			labels.push_back({ "NO DRAWING HERE!", pen.x, pen.y, LABEL_FRAMES });
			Sfx::play(Sfx::Id::NO_DRAW);
			return;   // 下面的「辨識、做出物件」都不做（文字飄動留到下一幀再更新，差一幀看不出來）
		}

		// 辨識這一筆，把結果文字放在筆畫的中心點
		const StrokeShape shape = ShapeClassifier::classify_stroke(stroke);
		double cx = 0, cy = 0;
		for(const Point &p : stroke) { cx += p.x; cy += p.y; }
		cx /= stroke.size();
		cy /= stroke.size();
		// 依辨識結果建立真正的物件
		std::unique_ptr<DrawnObject> obj = make_drawn(shape, stroke);
		// 物件可以換掉辨識文字（球依大小顯示 MARBLE / BOWLING），沒換就用辨識器的名字
		const char *text = (obj && obj->label()) ? obj->label() : ShapeClassifier::stroke_shape_name(shape);
		labels.push_back({ text, cx, cy, LABEL_FRAMES });
		// 畫成功「叮」、看不懂「噗」。成功的音高依種類：平台、牆低一點，彈簧、球高一點（聽得出畫出了什麼）
		if(obj) {
			const float pitch = shape == StrokeShape::WALL ? 0.85f : shape == StrokeShape::SPRING ? 1.25f
			                  : shape == StrokeShape::BALL ? 1.12f : 1.0f;
			Sfx::play(Sfx::Id::DRAWN_MADE, pitch);
		} else {
			Sfx::play(Sfx::Id::DRAW_FAIL);
		}
		if(obj) {
			// 最多 5 個：滿了就刪掉最舊的（vector 最前面那個），先進先出
			if(DC->drawn.size() >= MAX_DRAWN)
				DC->drawn.erase(DC->drawn.begin());
			DC->drawn.push_back(std::move(obj));
		}
	}

	// 文字往上飄，時間到就移除（erase-remove，跟清子彈同一招）
	for(Label &l : labels) { l.y -= 0.6; --l.timer; }
	labels.erase(std::remove_if(labels.begin(), labels.end(),
		[](const Label &l) { return l.timer <= 0; }), labels.end());
}

void FieldDrawer::draw() {
	FontCenter *FC = FontCenter::get_instance();

	if(recorder.is_drawing())
		Doodle::draw_strokes({ recorder.current() }, 0, 0, Sketch::seed());

	for(const Label &l : labels) {
		// 最後半秒淡出；premultiplied alpha，所以 r g b 也要乘上 alpha
		const float a = std::min(1.0f, l.timer / 30.0f);
		Sketch::text(FC->caviar_dreams[FontSize::MEDIUM], al_map_rgba_f(0.16f * a, 0.16f * a, 0.16f * a, a),
			l.x, l.y - 20, ALLEGRO_ALIGN_CENTRE, l.text);
	}
}

void FieldDrawer::reset() {
	recorder.cancel();
	labels.clear();
}