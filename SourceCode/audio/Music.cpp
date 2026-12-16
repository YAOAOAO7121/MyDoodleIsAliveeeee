#include "Music.h"
#include "../data/DataCenter.h"
#include <allegro5/allegro_audio.h>
#include <algorithm>
#include <cstdio>

namespace {
	constexpr int TRACKS = static_cast<int>(Music::Track::COUNT);
	// 順序跟 Track 一樣（NONE 沒有檔案）
	const char *const FILES[TRACKS] = {
		nullptr,
		"./assets/sound/growl.wav",             // MENU
		"./assets/sound/BackgroundMusic.wav",   // LEVEL
		"./assets/sound/clockwork_panic.wav",   // CLOCKWORK
		"./assets/sound/boss_phase1.wav",       // BOSS1
		"./assets/sound/boss_phase2.wav",       // BOSS2
	};
	constexpr float FADE_STEP = 1.0f / 60;   // 每幀淡入／淡出多少：60 幀 = 1 秒

	ALLEGRO_AUDIO_STREAM *streams[TRACKS] = {};
	bool tried[TRACKS] = {};    // 試著開過了（找不到檔案的話不要每幀一直重試）
	float level[TRACKS] = {};   // 每首目前的淡入程度：0 = 聽不到，1 = 全音量
	Music::Track cur = Music::Track::NONE;
	bool paused = false;

	int idx(Music::Track t) { return static_cast<int>(t); }

	// 用到的時候才打開（第一次播那首的時候）。測試程式沒有開音效系統，就什麼都不開
	ALLEGRO_AUDIO_STREAM *open(Music::Track t) {
		const int i = idx(t);
		if(streams[i] || tried[i] || !FILES[i]) return streams[i];
		tried[i] = true;
		if(!al_is_audio_installed() || !al_get_default_mixer()) return nullptr;
		// 4 個緩衝區、每個 2048 個取樣：大約 0.17 秒的存量。太少會斷斷續續，太多換曲時會慢半拍
		streams[i] = al_load_audio_stream(FILES[i], 4, 2048);
		if(!streams[i]) {
			std::fprintf(stderr, "[Music] cannot open %s\n", FILES[i]);
			return nullptr;
		}
		al_set_audio_stream_playmode(streams[i], ALLEGRO_PLAYMODE_LOOP);
		al_set_audio_stream_gain(streams[i], 0);
		al_attach_audio_stream_to_mixer(streams[i], al_get_default_mixer());
		al_set_audio_stream_playing(streams[i], false);   // 先不播，等 update() 淡入
		return streams[i];
	}
}

namespace Music {

void play(Track t) {
	if(t == cur) return;   // 已經在播（或正在淡入）：什麼都不做，音樂才不會每一關都從頭
	cur = t;
	open(t);   // 先打開；真正開始播交給 update()（暫停中換曲的話，解除暫停後 update() 才會讓它播）
}

void restart(Track t) {
	if(ALLEGRO_AUDIO_STREAM *s = open(t)) {
		al_rewind_audio_stream(s);
		level[idx(t)] = 0;   // 從頭、從小聲開始淡入
	}
	cur = Track::NONE;       // 讓下面的 play() 不會因為「已經在播」而跳過
	play(t);
}

void stop() {
	cur = Track::NONE;       // 每一首的目標都變成 0：update() 會把它們淡出
}

void set_paused(bool p) {
	paused = p;
	for(int i = 0; i < TRACKS; ++i)
		if(streams[i] && level[i] > 0) al_set_audio_stream_playing(streams[i], !p);
}

void update() {
	if(paused) return;
	const float volume = DataCenter::get_instance()->music_volume;
	for(int i = 1; i < TRACKS; ++i) {
		const float target = (i == idx(cur)) ? 1.0f : 0.0f;
		if(level[i] < target) level[i] = std::min(target, level[i] + FADE_STEP);
		if(level[i] > target) level[i] = std::max(target, level[i] - FADE_STEP);
		if(!streams[i]) continue;
		al_set_audio_stream_gain(streams[i], level[i] * volume);
		if(target > 0 && !al_get_audio_stream_playing(streams[i]))
			al_set_audio_stream_playing(streams[i], true);   // 要淡入的：確定它在播
		// 完全淡出了：停下來、倒帶。下次再播這首就從頭開始（例如回到主選單，選單音樂從頭）
		if(level[i] == 0 && target == 0 && al_get_audio_stream_playing(streams[i])) {
			al_set_audio_stream_playing(streams[i], false);
			al_rewind_audio_stream(streams[i]);
		}
	}
}

void shutdown() {
	for(int i = 0; i < TRACKS; ++i) {
		if(streams[i]) al_destroy_audio_stream(streams[i]);
		streams[i] = nullptr;
		tried[i] = false;
		level[i] = 0;
	}
	cur = Track::NONE;
	paused = false;
}

Track current() { return cur; }

Track for_stage(int stage, bool boss) {
	if(boss) return Track::BOSS1;           // Boss 半血時由 RedPenBoss 自己換成 BOSS2
	if(stage <= 2) return Track::LEVEL;     // 第 1～2 關：筆記本、幾何塔
	return Track::CLOCKWORK;                // 第 3～5 關：越來越緊張
}

}
