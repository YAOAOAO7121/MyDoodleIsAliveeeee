#include "Sfx.h"
#include "../data/DataCenter.h"
#include "../doodle/ShapeClassifier.h"   // DoodleType
#include <allegro5/allegro_audio.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

namespace {
	// 一個音效的設定：檔名、音量（0～1，乘在玩家調的 Sound FX 音量上）、冷卻幾幀、音高隨機變化多少
	struct Spec { const char *file; float gain; int cooldown; float jitter; };

	// ★ 這張表的順序一定要跟 Sfx.h 的 enum 一模一樣（init() 會用 static_assert 檢查數量）
	// 冷卻：同一個聲音在這幾幀內又被叫，就略過。例如連射、一顆保齡球連撞三隻怪，不會疊成一團噪音
	// jitter：每次播放音高隨機 ±這麼多（0.05 = ±5%）。同一個聲音每次都一模一樣，聽久了很像機器
	const Spec SPECS[] = {
		// 戰鬥
		{ "shoot_normal",  0.35f, 3, 0.06f },
		{ "shoot_lance",   0.45f, 3, 0.04f },
		{ "shoot_spread",  0.40f, 3, 0.05f },
		{ "shoot_bounce",  0.40f, 3, 0.06f },
		{ "shoot_homing",  0.38f, 3, 0.05f },
		{ "ink_empty",     0.40f, 10, 0.05f },
		{ "enemy_hit",     0.55f, 4, 0.10f },
		{ "enemy_down",    0.65f, 4, 0.08f },
		{ "boss_down",     0.90f, 30, 0.0f },
		{ "player_hurt",   0.70f, 10, 0.04f },
		{ "player_death",  0.75f, 60, 0.0f },
		{ "fall_pit",      0.60f, 30, 0.0f },
		{ "drawn_break",   0.80f, 4, 0.08f },
		{ "perfect",       0.70f, 6, 0.0f },
		{ "boss_throw",    0.55f, 6, 0.05f },
		{ "boss_cross",    0.60f, 6, 0.05f },
		{ "boss_phase2",   0.85f, 60, 0.0f },
		{ "ring_pop",      0.45f, 3, 0.10f },
		{ "plane_dive",    0.45f, 10, 0.06f },
		{ "eraser_rub",    0.30f, 2, 0.15f },
		{ "erased",        0.60f, 6, 0.08f },
		// 移動與道具
		{ "jump",          0.35f, 4, 0.03f },
		{ "land",          0.35f, 8, 0.10f },
		{ "spring",        0.55f, 6, 0.05f },
		{ "pick_charcoal", 0.55f, 3, 0.0f },
		{ "pick_whiteout", 0.60f, 3, 0.0f },
		{ "bomb",          0.85f, 10, 0.0f },
		{ "swap_erase",    0.55f, 10, 0.0f },
		{ "swap_draw",     0.55f, 10, 0.0f },
		// 畫畫
		{ "drawn_made",    0.45f, 3, 0.0f },
		{ "draw_fail",     0.45f, 3, 0.04f },
		// 介面、過關
		{ "ui_move",       0.30f, 2, 0.0f },
		{ "ui_ok",         0.40f, 3, 0.0f },
		{ "ui_back",       0.40f, 3, 0.0f },
		{ "ui_deny",       0.35f, 6, 0.0f },
		{ "level_clear",   0.60f, 30, 0.0f },
		{ "page_flip",     0.55f, 30, 0.0f },
		{ "game_over",     0.65f, 60, 0.0f },
		{ "game_clear",    0.70f, 60, 0.0f },
		{ "unlock",        0.55f, 30, 0.0f },
		{ "hero_done",     0.55f, 30, 0.0f },
		// 塗鴉的家
		{ "pet_hop",       0.40f, 3, 0.06f },
		{ "pet_grab",      0.35f, 3, 0.05f },
		{ "pet_throw",     0.45f, 6, 0.05f },
		{ "pet_note",      0.25f, 8, 0.04f },
		{ "pet_heart",     0.25f, 8, 0.04f },
		{ "pet_bang",      0.22f, 8, 0.05f },
		{ "pet_question",  0.25f, 8, 0.04f },
		{ "door_open",     0.50f, 20, 0.0f },
		{ "door_close",    0.50f, 20, 0.0f },
		{ "whistle",       0.35f, 20, 0.0f },
		{ "ball_kick",     0.40f, 4, 0.08f },
		{ "bed_boing",     0.30f, 6, 0.05f },
		// 特殊地形與衝撞（12/21）
		{ "dash",          0.55f, 20, 0.03f },
		{ "wall_tink",     0.35f, 8, 0.10f },
		{ "wall_crack",    0.60f, 4, 0.06f },
		{ "wall_break",    0.80f, 10, 0.04f },
		{ "switch_hit",    0.60f, 10, 0.0f },
		{ "gate_open",     0.60f, 20, 0.0f },
		{ "no_draw",       0.45f, 10, 0.0f },
		{ "floor_tear",    0.85f, 30, 0.0f },
		// 打擊感（12/21 第 14 步）
		{ "slowmo",        0.55f, 20, 0.0f },
		{ "pen_snap",      0.90f, 30, 0.0f },
		{ "stamp",         0.95f, 30, 0.0f },
	};
	constexpr int COUNT = static_cast<int>(Sfx::Id::COUNT);
	// 編譯時就檢查：表的長度跟 enum 不一樣（多加了一個音效卻忘了加表），直接編譯失敗，不會等到遊戲裡才出錯
	static_assert(sizeof(SPECS) / sizeof(SPECS[0]) == COUNT, "SPECS 的數量要跟 Sfx::Id 一樣");

	constexpr char DIR[] = "./assets/sound/sfx/";

	// 「聲道池」：先準備好 VOICES 個播放器，輪流拿來播。
	// 為什麼不每次 new 一個？射擊一秒好幾發，每次建立、播完再刪掉很浪費；而且同時最多就這麼多聲音，
	// 滿了的話就把「最早開始播的那個」搶過來用 —— 最舊的聲音通常也快播完了，被切掉最不明顯
	constexpr int VOICES = 24;

	ALLEGRO_SAMPLE *samples[COUNT] = {};
	ALLEGRO_SAMPLE_INSTANCE *voices[VOICES] = {};
	long long voice_started[VOICES] = {};   // 第幾幀開始播的（搶聲道時找最舊的）
	// 第幾幀會播完。為什麼自己算，不問 al_get_sample_instance_playing()？
	// 因為 Allegro 呼叫 al_play_sample_instance() 之後，要等音效執行緒處理過，「正在播」才會變成 true。
	// 同一幀播兩個聲音時，第二個會以為第一個的聲道還空著，把它搶走 —— 結果只聽到一個
	long long voice_end[VOICES] = {};
	int cooldown[COUNT] = {};
	int counts[COUNT] = {};
	long long frame = 0;
	bool ready = false;

	// 沙沙聲：一個一直在循環播放的播放器，用音量控制有沒有聲音（音量 0 = 聽不到）
	ALLEGRO_SAMPLE *pencil_sample = nullptr;
	ALLEGRO_SAMPLE_INSTANCE *pencil_voice = nullptr;
	double pencil_fed = -1;      // 這一幀被告知筆移動了多少；-1 = 這一幀沒人告知
	float pencil_level = 0;      // 目前的音量（0～1），慢慢追向目標，才不會一下有一下沒有

	std::mt19937 rng(1215);

	float sfx_volume() { return DataCenter::get_instance()->sfx_volume; }

	// 冷卻檢查 + 記一筆。回傳 false = 這次不播
	bool accept(Sfx::Id id) {
		const int i = static_cast<int>(id);
		if(cooldown[i] > 0) return false;
		cooldown[i] = SPECS[i].cooldown;
		++counts[i];
		return true;
	}

	void start_voice(Sfx::Id id, float pitch, float pan, float gain_k) {
		if(!ready) return;
		const int i = static_cast<int>(id);
		if(!samples[i]) return;   // 這個檔案沒載到：安靜就好
		// 找一個空著的聲道；都在忙就搶最早開始的那個
		int v = -1;
		for(int k = 0; k < VOICES && v < 0; ++k)
			if(voice_end[k] < frame) v = k;
		if(v < 0) v = static_cast<int>(std::min_element(voice_started, voice_started + VOICES) - voice_started);

		const Spec &s = SPECS[i];
		const float jit = s.jitter > 0 ? std::uniform_real_distribution<float>(-s.jitter, s.jitter)(rng) : 0.0f;
		const float speed = std::max(0.25f, pitch * (1.0f + jit));
		ALLEGRO_SAMPLE_INSTANCE *inst = voices[v];
		al_set_sample(inst, samples[i]);   // 換成這個音效（正在播的會先停掉）
		al_set_sample_instance_playmode(inst, ALLEGRO_PLAYMODE_ONCE);
		al_set_sample_instance_gain(inst, s.gain * sfx_volume() * gain_k);
		al_set_sample_instance_speed(inst, speed);   // 播放速度 = 音高（播得快 → 音高、也變短）
		al_set_sample_instance_pan(inst, std::max(-1.0f, std::min(1.0f, pan)));
		al_set_sample_instance_position(inst, 0);
		al_play_sample_instance(inst);
		voice_started[v] = frame;
		// 長度（秒）= 取樣數 ÷ 每秒取樣數 ÷ 速度；× 60 變成幀數，+1 多留一幀比較保險
		const double secs = al_get_sample_length(samples[i]) / static_cast<double>(al_get_sample_frequency(samples[i])) / speed;
		voice_end[v] = frame + static_cast<long long>(std::ceil(secs * 60)) + 1;
	}
}

namespace Sfx {

bool init() {
	shutdown();   // 重複呼叫也不會漏掉舊的
	ALLEGRO_MIXER *mixer = al_get_default_mixer();
	if(!mixer) return false;
	bool all_found = true;
	for(int i = 0; i < COUNT; ++i) {
		const std::string path = std::string(DIR) + SPECS[i].file + ".wav";
		samples[i] = al_load_sample(path.c_str());
		if(!samples[i]) {
			std::fprintf(stderr, "[Sfx] missing sound file: %s (this sound will be silent)\n", path.c_str());
			all_found = false;
		}
	}
	for(int k = 0; k < VOICES; ++k) {
		voices[k] = al_create_sample_instance(nullptr);
		al_attach_sample_instance_to_mixer(voices[k], mixer);
		voice_started[k] = 0;
		voice_end[k] = -1;
	}
	pencil_sample = al_load_sample((std::string(DIR) + "pencil_loop.wav").c_str());
	if(pencil_sample) {
		pencil_voice = al_create_sample_instance(pencil_sample);
		al_attach_sample_instance_to_mixer(pencil_voice, mixer);
		al_set_sample_instance_playmode(pencil_voice, ALLEGRO_PLAYMODE_LOOP);
		al_set_sample_instance_gain(pencil_voice, 0);
		al_play_sample_instance(pencil_voice);
	} else {
		all_found = false;
	}
	ready = true;
	return all_found;
}

void shutdown() {
	ready = false;
	// 先刪播放器，再刪音效資料：播放器還指著資料的時候就刪資料，會讀到已經釋放的記憶體
	for(int k = 0; k < VOICES; ++k)
		if(voices[k]) { al_destroy_sample_instance(voices[k]); voices[k] = nullptr; }
	if(pencil_voice) { al_destroy_sample_instance(pencil_voice); pencil_voice = nullptr; }
	for(int i = 0; i < COUNT; ++i)
		if(samples[i]) { al_destroy_sample(samples[i]); samples[i] = nullptr; }
	if(pencil_sample) { al_destroy_sample(pencil_sample); pencil_sample = nullptr; }
	pencil_level = 0;
}

void play(Id id, float pitch, float pan) {
	if(!accept(id)) return;
	start_voice(id, pitch, pan, 1.0f);
}

void play_at(Id id, double world_x, float pitch) {
	DataCenter *DC = DataCenter::get_instance();
	const double half = DC->view_w() / 2.0;   // 看得到的世界的一半（鏡頭拉遠時比較寬）
	// d：離畫面中間多遠，以「半個畫面寬」為單位。0 = 正中間，1 = 剛好在畫面邊緣
	const double d = (world_x - (DC->camera_x + half)) / half;
	const double far = std::fabs(d);
	if(far > 1.4) return;   // 畫面外太遠：玩家看不到的東西發出聲音，會以為哪裡出錯了（也不記一筆）
	if(!accept(id)) return;
	// 在畫面外一點點（1～1.4）：越遠越小聲。左右聲道只用一半（0.5），全偏一邊戴耳機會很不舒服
	const float gain_k = far <= 1.0 ? 1.0f : static_cast<float>((1.4 - far) / 0.4);
	start_voice(id, pitch, static_cast<float>(std::max(-1.0, std::min(1.0, d))) * 0.5f, gain_k);
}

void pencil(double moved_px) {
	pencil_fed = std::max(pencil_fed, moved_px);
}

void update() {
	++frame;
	for(int &c : cooldown) if(c > 0) --c;

	// 沙沙聲：筆動得越快越大聲（每幀移動 8 px 以上就是最大聲）；這一幀沒畫 → 目標是 0
	const float target = pencil_fed > 0 ? static_cast<float>(std::min(1.0, pencil_fed / 8.0)) : 0.0f;
	pencil_fed = -1;
	// 每幀往目標靠近 35%：大約 6 幀（0.1 秒）就跟上，不會一頓一頓
	pencil_level += (target - pencil_level) * 0.35f;
	if(pencil_level < 0.001f) pencil_level = 0;
	if(ready && pencil_voice) {
		al_set_sample_instance_gain(pencil_voice, 0.40f * pencil_level * sfx_volume());
		al_set_sample_instance_speed(pencil_voice, 0.9f + 0.25f * pencil_level);   // 畫得快，音也稍微高一點
	}
}

float body_pitch(DoodleType t) {
	switch(t) {
		case DoodleType::TALL:    return 0.82f;   // 高個子：聲音低
		case DoodleType::LONG:    return 0.92f;
		case DoodleType::BALL:    return 1.18f;   // 圓滾滾：聲音高
		case DoodleType::COMPLEX: return 1.00f;
		case DoodleType::NORMAL:  return 1.06f;
	}
	return 1.0f;
}

int played(Id id) { return counts[static_cast<int>(id)]; }

void reset_counts() {
	for(int &c : counts) c = 0;
	for(int &c : cooldown) c = 0;
}

}
