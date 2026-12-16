#include "Pet.h"
#include "../render/Render.h"
#include "../data/FontCenter.h"
#include "../effect/RedPen.h"
#include "../data/DataCenter.h"
#include "../audio/Sfx.h"
#include <algorithm>
#include <cmath>
#include <allegro5/allegro_primitives.h>

namespace {
	// 在家裡比在關卡裡悠閒：速度和跳躍都打折（乘上體型本來的數值）
	constexpr double WALK_K  = 0.35;    // 隨便走走
	constexpr double COME_K  = 0.70;    // 被召集、追球：小跑步
	constexpr double LEAVE_K = 0.50;    // 走出門：慢慢走
	constexpr double JUMP_K  = 0.75;    // 被點：跳的力道（TALL 15 × 0.75 → 大約跳 100 px）
	constexpr double SHELF_JUMP_K = 0.85;   // 自己要跳上架子：用力一點（TALL 約 135 px、LONG 約 73 px）
	constexpr double CLIMB_K = 0.40;    // 爬梯子的速度

	constexpr int    IDLE_MIN = 60, IDLE_MAX = 200;   // 發呆 1～3.3 秒後挑下一件事
	constexpr double WANDER   = 220;                  // 一次最多走多遠
	constexpr double THROW_MAX = 25;                  // 丟出去的速度上限（滑鼠甩太快會飛出畫面）
	constexpr double BOUNCE_MIN = 5;                  // 落地速度超過這個就彈一下
	constexpr double DIZZY_SPEED = 14;                // 落地速度超過這個：頭暈冒「?」
	constexpr int    WAVE_FRAMES = 70;                // 在門口揮手多久
	constexpr int    SQUASH_FRAMES = 10;
	constexpr int    GREET_FRAMES = 50;               // 打招呼多久
	constexpr double CEILING = 10;                    // 丟太高：撞到天花板
	constexpr double PI = 3.14159265358979;

	// 發呆完挑活動的機率（權重）：不是每次都有家具可以玩，沒有的就不算進去
	constexpr int W_WANDER = 45, W_BALL = 18, W_BED = 14, W_SHELF = 22;

	ALLEGRO_COLOR pencil() { return al_map_rgb(40, 40, 40); }
	double clamp(double v, double lo, double hi) { return std::max(lo, std::min(v, hi)); }

	// 半透明：這個專案用的是 Allegro 預設的「預乘 alpha」，所以 r、g、b 也要乘上 a（跟 Paint::color 一樣）
	ALLEGRO_COLOR faded(float r, float g, float b, float a) { return al_map_rgba_f(r * a, g * a, b * a, a); }

	// 住戶在畫面左邊，聲音就從左邊出來（只偏一點點：0.4）
	float pan_of(double x) {
		const double half = DataCenter::get_instance()->window_width / 2.0;
		return static_cast<float>(clamp((x - half) / half, -1, 1) * 0.4);
	}
	// 符號 → 叫聲。ZZZ 沒有聲音（睡著了還一直叫會很吵）
	bool voice_of(Pet::Bubble b, Sfx::Id &id) {
		switch(b) {
			case Pet::Bubble::NOTE:     id = Sfx::Id::PET_NOTE;     return true;
			case Pet::Bubble::HEART:    id = Sfx::Id::PET_HEART;    return true;
			case Pet::Bubble::BANG:     id = Sfx::Id::PET_BANG;     return true;
			case Pet::Bubble::QUESTION: id = Sfx::Id::PET_QUESTION; return true;
			default:                    return false;
		}
	}
}

Pet::Pet(std::shared_ptr<Doodle> d, int slot, double x, double floor_y)
	: doodle(std::move(d)), slot(slot), x(x), y(floor_y), rng(1234u + static_cast<unsigned>(slot) * 7919u) {
	type   = ShapeClassifier::classify(doodle->get_strokes());
	traits = &ShapeClassifier::traits_of(type);
	w = doodle->get_width();
	h = doodle->get_height();
	target_x = x;
	prev_y = y;
	timer = std::uniform_int_distribution<int>(10, IDLE_MAX)(rng);   // 每隻第一次出發的時間錯開
	sleep_at = SLEEP_AFTER + std::uniform_int_distribution<int>(0, 600)(rng);
	greet_cd = std::uniform_int_distribution<int>(120, 400)(rng);   // 一進門不要馬上全部互相打招呼
	face_left = (rng() % 2) == 0;
}

double Pet::max_jump() const {
	const double v = traits->jump_speed * SHELF_JUMP_K;
	return v * v / (2 * GRAVITY);   // 等加速度：v² = 2gh
}

// ───────────────────────── 每幀更新 ─────────────────────────

int Pet::surface_under(const Room &room) const {
	if(y >= room.floor - 0.5) return -1;
	for(size_t i = 0; i < room.surfaces.size(); ++i) {
		const Surface &s = room.surfaces[i];
		// 彈簧床不能站：踩上去就會被彈起來
		if(!s.bouncy && std::fabs(s.y - y) < 0.75 && x >= s.x0 - 1 && x <= s.x1 + 1) return static_cast<int>(i);
	}
	return -2;
}

void Pet::start_falling(State r) {
	resume = r;
	vx = (state == State::WALK || state == State::LEAVE || state == State::COME) ? (face_left ? -1.0 : 1.0) : 0.0;   // 走出邊緣：順著走的方向掉
	vy = 0;
	state = State::AIR;
	thrown = false;
}

void Pet::update(const Room &room) {
	++frame;
	bounce_surface = -1;
	if(bubble_timer > 0 && --bubble_timer == 0) bubble = Bubble::NONE;
	if(squash > 0) --squash;
	if(greet_cd > 0) --greet_cd;
	const double lo = room.left + w / 2, hi = room.right - w / 2;   // 身體中心能到的範圍

	// 站著的狀態：腳下還有沒有東西？走出架子邊緣、架子被擦掉，都會開始往下掉
	const bool standing = state == State::IDLE || state == State::WALK || state == State::SLEEP || state == State::COME
	                   || state == State::GREET || state == State::LEAVE;
	if(standing && surface_under(room) == -2) {
		if(state == State::SLEEP) wake();
		start_falling((state == State::LEAVE || state == State::COME) ? state : State::IDLE);   // 放生、召集的路上掉下去：落地後繼續
	}

	switch(state) {
		case State::IDLE:
			if(++bored >= sleep_at) {
				state = State::SLEEP;
				timer = std::uniform_int_distribution<int>(600, 1200)(rng);   // 睡 10～20 秒，自己醒來
				break;
			}
			if(--timer <= 0) choose_activity(room);
			break;
		case State::WALK: {
			++bored;
			double speed = traits->move_speed * WALK_K;
			if(plan == Plan::BALL) {
				// 追球：球會滾，每幀重新對準；追太久或球跑到高處就放棄
				if(plan_idx < 0 || plan_idx >= static_cast<int>(room.balls.size()) || --plan_timer <= 0
				   || room.balls[plan_idx].y + room.balls[plan_idx].r < y - 70) {
					state = State::IDLE;
					timer = IDLE_MIN;
					break;
				}
				target_x = clamp(room.balls[plan_idx].x, lo, hi);
				speed = traits->move_speed * COME_K;
			}
			walk_toward(target_x, speed);
			if(x == target_x) arrive(room);
			break;
		}
		case State::SLEEP:
			if(--timer <= 0) {   // 睡飽了：伸個懶腰（冒音符）繼續逛
				wake();
				say(Bubble::NOTE, 40);
				break;
			}
			if(bubble != Bubble::ZZZ || bubble_timer < 10) say(Bubble::ZZZ, 120);   // 睡著的時候一直冒 zzz
			break;
		case State::AIR: {
			prev_y = y;
			vy += GRAVITY;
			x += vx;
			y += vy;
			// 左右牆：彈回來，少一點速度
			if(x < lo) { x = lo; vx = -vx * 0.6; }
			if(x > hi) { x = hi; vx = -vx * 0.6; }
			// 天花板
			if(y - h < CEILING) { y = CEILING + h; vy = std::fabs(vy) * 0.3; }
			// 往下掉的時候，腳「從上面穿過」某個面 → 落在那個面上。往上的時候直接穿過去（單向平台）
			if(vy > 0) {
				int best = -1;
				for(size_t i = 0; i < room.surfaces.size(); ++i) {
					const Surface &s = room.surfaces[i];
					if(prev_y <= s.y + 0.01 && y >= s.y && x >= s.x0 && x <= s.x1 && y < room.floor
					   && (best < 0 || s.y < room.surfaces[best].y))   // 一幀穿過兩個面：落在上面那個
						best = static_cast<int>(i);
				}
				if(best >= 0) { land(room, &room.surfaces[best], best); break; }
			}
			if(y >= room.floor) land(room, nullptr, -1);
			break;
		}
		case State::HELD:
			swing *= 0.85;   // 滑鼠停下來，身體就慢慢不晃
			break;
		case State::CLIMB: {
			// 梯子被擦掉了（或換了位置）：手一滑掉下來
			if(plan_idx < 0 || plan_idx >= static_cast<int>(room.ladders.size()) || std::fabs(room.ladders[plan_idx].x - x) > 2) {
				start_falling(State::IDLE);
				break;
			}
			const Ladder &L = room.ladders[plan_idx];
			const double sp = std::max(0.8, traits->move_speed * CLIMB_K);
			walk_phase += 0.2;
			if(climb_dir < 0) {
				y -= sp;
				if(y <= L.top) {
					if(L.shelf >= 0 && L.shelf < static_cast<int>(room.surfaces.size())) {
						// 爬到頂了：跨到架子上
						const Surface &s = room.surfaces[L.shelf];
						y = s.y;
						x = clamp(L.x, s.x0 + 4, s.x1 - 4);
						state = State::IDLE;
						timer = std::uniform_int_distribution<int>(IDLE_MIN, IDLE_MAX)(rng);
						say(Bubble::NOTE, 45);
					} else {
						climb_dir = 1;   // 上面沒地方站：爬下來
					}
				}
			} else {
				y += sp;
				if(y >= L.bottom) {
					y = room.floor;
					state = State::IDLE;
					timer = std::uniform_int_distribution<int>(IDLE_MIN, IDLE_MAX)(rng);
				}
			}
			break;
		}
		case State::GREET:
			if(--timer <= 0) {
				state = State::IDLE;
				timer = std::uniform_int_distribution<int>(IDLE_MIN, IDLE_MAX)(rng);
			}
			break;
		case State::COME:
			walk_toward(target_x, traits->move_speed * COME_K);
			if(x == target_x) {
				state = State::IDLE;
				timer = IDLE_MAX;          // 到了先乖乖待一下
				say(Bubble::HEART, 60);
			}
			break;
		case State::LEAVE:
			if(timer == 0) {
				walk_toward(room.door_x, traits->move_speed * LEAVE_K);
				if(x == room.door_x && y >= room.floor - 0.5) {   // 走到門口了：轉過來面向房間揮手
					timer = WAVE_FRAMES;
					face_left = true;
					say(Bubble::HEART, WAVE_FRAMES);
				}
			} else if(--timer <= 0) {
				state = State::GONE;
			}
			break;
		case State::ENTER:
			walk_toward(target_x, traits->move_speed * WALK_K);
			if(x == target_x) {
				state = State::IDLE;
				timer = IDLE_MAX;
				say(Bubble::NOTE, 60);
			}
			break;
		case State::WAIT:
			if(x != target_x) walk_toward(target_x, traits->move_speed * WALK_K);   // 讓路
			if(bubble_timer < 10) say(Bubble::QUESTION, 120);
			break;
		case State::GONE:
			break;
	}
	// 站在地板上的：腳一定貼著地板
	if(state != State::AIR && state != State::HELD && state != State::CLIMB && y > room.floor - 0.5) y = room.floor;
}

void Pet::walk_toward(double tx, double speed) {
	const double dx = tx - x;
	if(std::fabs(dx) <= speed) { x = tx; return; }   // 最後一步：剛好停在目標，不要來回抖
	x += (dx > 0 ? speed : -speed);
	face_left = dx < 0;
	walk_phase += 0.25;
}

void Pet::go(Plan p, double tx, int idx) {
	plan = p;
	plan_idx = idx;
	target_x = tx;
	plan_timer = (p == Plan::BALL) ? 420 : 900;
	state = State::WALK;
}

void Pet::choose_activity(const Room &room) {
	const double lo = room.left + w / 2, hi = room.right - w / 2;
	auto rand_int = [this](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
	const int si = surface_under(room);

	// 1. 在架子上：多半會想下去（爬梯子或從邊緣跳下去），偶爾在上面走一走
	if(si >= 0) {
		const Surface &s = room.surfaces[si];
		int li = -1;
		for(size_t i = 0; i < room.ladders.size(); ++i)
			if(room.ladders[i].shelf == si) li = static_cast<int>(i);
		if(rand_int(0, 99) < 35 && s.x1 - s.x0 > 40) {
			go(Plan::WANDER, std::uniform_real_distribution<double>(s.x0 + 6, s.x1 - 6)(rng));
		} else if(li >= 0 && rand_int(0, 99) < 70) {
			go(Plan::LADDER_DOWN, clamp(room.ladders[li].x, s.x0, s.x1), li);
		} else {
			// 往比較近的邊緣走，走出去就會掉下來（腳下沒東西 → AIR）
			const bool left_edge = (x - s.x0) < (s.x1 - x);
			double tx = left_edge ? s.x0 - 4 : s.x1 + 4;
			if(tx < lo || tx > hi) tx = left_edge ? s.x1 + 4 : s.x0 - 4;   // 架子貼著牆：從另一邊下去
			go(Plan::HOP_DOWN, clamp(tx, lo, hi));
		}
		return;
	}

	// 2. 在地板上：看房間裡有什麼，把「做得到的活動」放進候選
	std::vector<int> balls, beds;
	std::vector<std::pair<int, int>> shelves;   // (面, 梯子)：梯子 = -1 代表用跳的
	for(size_t i = 0; i < room.balls.size(); ++i)
		if(room.balls[i].y + room.balls[i].r >= room.floor - 6) balls.push_back(static_cast<int>(i));   // 只追地上的球
	for(size_t i = 0; i < room.surfaces.size(); ++i) {
		const Surface &s = room.surfaces[i];
		if(s.bouncy) { beds.push_back(static_cast<int>(i)); continue; }
		if(room.floor - s.y + 14 <= max_jump()) shelves.push_back({ static_cast<int>(i), -1 });   // 跳得上去
		for(size_t k = 0; k < room.ladders.size(); ++k)
			if(room.ladders[k].shelf == static_cast<int>(i)) shelves.push_back({ static_cast<int>(i), static_cast<int>(k) });
	}
	const int wb = balls.empty() ? 0 : W_BALL, wd = beds.empty() ? 0 : W_BED, ws = shelves.empty() ? 0 : W_SHELF;
	int r = rand_int(0, W_WANDER + wb + wd + ws - 1);
	if(r < W_WANDER) {
		// 隨便挑一個方向走一段；撞到牆邊就往另一邊
		const double d = std::uniform_real_distribution<double>(60, WANDER)(rng);
		const double dir = (rng() % 2) ? 1 : -1;
		go(Plan::WANDER, clamp(x + dir * d, lo, hi));
		return;
	}
	r -= W_WANDER;
	if(r < wb) {
		const int b = balls[rand_int(0, static_cast<int>(balls.size()) - 1)];
		go(Plan::BALL, clamp(room.balls[b].x, lo, hi), b);
		return;
	}
	r -= wb;
	if(r < wd) {
		const int b = beds[rand_int(0, static_cast<int>(beds.size()) - 1)];
		const Surface &s = room.surfaces[b];
		go(Plan::BED, clamp(clamp(x, s.x0 + 10, s.x1 - 10), lo, hi), b);
		return;
	}
	const auto pick = shelves[rand_int(0, static_cast<int>(shelves.size()) - 1)];
	const Surface &s = room.surfaces[pick.first];
	if(pick.second >= 0) go(Plan::LADDER_UP, room.ladders[pick.second].x, pick.second);
	else                 go(Plan::SHELF, clamp(clamp(x, s.x0 + 6, s.x1 - 6), lo, hi), pick.first);   // 走到架子正下方，往上跳
}

void Pet::arrive(const Room &room) {
	auto idle = [this]() {
		state = State::IDLE;
		timer = std::uniform_int_distribution<int>(IDLE_MIN, IDLE_MAX)(rng);
	};
	switch(plan) {
		case Plan::WANDER:
		case Plan::HOP_DOWN:   // 走到了卻還在架子上（例如邊緣被牆擋住）：那就算了
		case Plan::BALL:       // 追球的「到了」由 DoodleHome 的踢球判斷；這裡不會發生
			idle();
			break;
		case Plan::SLEEP_NEAR:
			state = State::SLEEP;
			face_left = sleep_face;
			timer = std::uniform_int_distribution<int>(600, 1200)(rng);
			bored = sleep_at;
			break;
		case Plan::SHELF: {
			if(plan_idx < 0 || plan_idx >= static_cast<int>(room.surfaces.size())) { idle(); break; }
			// 跳的高度剛好超過架子 14 px，落下來就站上去了；跳不到的話用盡全力跳（然後掉回地上）
			const double need = y - room.surfaces[plan_idx].y + 14;
			vy = -std::sqrt(2 * GRAVITY * std::min(need, max_jump()));
			vx = 0;
			state = State::AIR;
			resume = State::IDLE;
			thrown = false;
			Sfx::play(Sfx::Id::PET_HOP, Sfx::body_pitch(type), pan_of(x));
			break;
		}
		case Plan::BED:
			if(plan_idx < 0 || plan_idx >= static_cast<int>(room.surfaces.size())) { idle(); break; }
			vy = -7.5;                     // 小跳一下，跳上床面
			vx = 0;
			bounces_left = 3 + static_cast<int>(rng() % 3);
			state = State::AIR;
			resume = State::IDLE;
			thrown = false;
			break;
		case Plan::LADDER_UP:
		case Plan::LADDER_DOWN:
			if(plan_idx < 0 || plan_idx >= static_cast<int>(room.ladders.size())) { idle(); break; }
			x = room.ladders[plan_idx].x;
			climb_dir = (plan == Plan::LADDER_UP) ? -1 : 1;
			state = State::CLIMB;
			break;
	}
}

void Pet::land(const Room &room, const Surface *s, int si) {
	if(s && s->bouncy) {
		// 彈簧床：一定會被彈起來
		bounce_surface = si;
		squash = SQUASH_FRAMES;
		Sfx::play(Sfx::Id::BED_BOING, Sfx::body_pitch(type), pan_of(x));
		const double mid = (s->x0 + s->x1) / 2;
		// 從哪一邊下床：比較近的那邊；但那邊如果被牆擋住（床靠著牆），就從另一邊下。
		// 不檢查的話：往牆那邊彈 → 撞牆彈回床上 → 再往牆那邊彈……永遠下不了床（測試抓到的）
		const double lo = room.left + w / 2, hi = room.right - w / 2;
		double dir_out = (x < mid) ? -1 : 1;
		if(dir_out > 0 && s->x1 + 2 >= hi) dir_out = -1;
		else if(dir_out < 0 && s->x0 - 2 <= lo) dir_out = 1;
		const double to_edge = (dir_out < 0) ? (x - s->x0) : (s->x1 - x);   // 往外離開床還要多遠
		if(bounces_left > 0) {
			// 自己來玩的：彈幾下，每下往床中間靠一點；最後一下順便跳下床
			--bounces_left;
			vy = -BED_SPEED * std::uniform_real_distribution<double>(0.92, 1.08)(rng);
			vx = clamp((mid - x) * 0.03, -1.5, 1.5);
			if(bounces_left == 0) {
				const double air = 2 * BED_SPEED / GRAVITY;   // 彈一次在空中幾幀
				vx = dir_out * (to_edge + 12) / air;
				say(Bubble::NOTE, 50);
			}
		} else {
			// 被丟上來、不小心掉上來的：彈一下就往外飛下床（不然會一直彈下去）
			vy = -std::max(6.0, std::fabs(vy) * 0.8);
			const double air = 2 * -vy / GRAVITY;
			vx = dir_out * std::max(std::fabs(vx), (to_edge + 12) / air);
		}
		y = s->y;
		return;
	}
	y = s ? s->y : room.floor;
	if(vy > DIZZY_SPEED) dizzy = true;
	if(vy > BOUNCE_MIN) {
		// 摔得夠重：「咚」一聲彈起來一點，水平也慢下來
		Sfx::play(Sfx::Id::LAND, Sfx::body_pitch(type), pan_of(x));
		vy = -vy * 0.35;
		vx *= 0.7;
		squash = SQUASH_FRAMES;
		return;
	}
	// 站好了
	vx = vy = 0;
	squash = SQUASH_FRAMES;
	thrown = false;
	state = resume;
	resume = State::IDLE;
	if(state == State::IDLE) timer = std::uniform_int_distribution<int>(IDLE_MIN, IDLE_MAX)(rng);
	if(dizzy) { say(Bubble::QUESTION, 90); dizzy = false; }
}

void Pet::wake() {
	bored = 0;
	sleep_at = SLEEP_AFTER + std::uniform_int_distribution<int>(0, 600)(rng);
	if(state == State::SLEEP) { state = State::IDLE; timer = IDLE_MIN; }
	if(bubble == Bubble::ZZZ) bubble = Bubble::NONE;
}

void Pet::say(Bubble b, int frames) {
	if(b == bubble && bubble_timer > 0) {
		// 同一個符號還在：延長就好，不要重新淡入（門口一直冒的「?」、睡覺的 zzz 才不會一閃一閃）
		bubble_life += frames - bubble_timer;
		bubble_timer = frames;
		return;
	}
	// 冒「新的」符號才出聲
	Sfx::Id id;
	if(voice_of(b, id)) Sfx::play(id, Sfx::body_pitch(type) * 1.1f, pan_of(x));   // 每隻的聲音高低跟體型有關
	bubble = b;
	bubble_timer = frames;
	bubble_life = std::max(1, frames);
}

// ───────────────────────── 滑鼠操作 ─────────────────────────

bool Pet::can_interact() const {
	return state != State::LEAVE && state != State::ENTER && state != State::GONE && state != State::WAIT;
}

bool Pet::contains(double mx, double my) const {
	constexpr double PAD = 6;   // 線條很細的角色也點得到
	return mx >= x - w / 2 - PAD && mx <= x + w / 2 + PAD && my >= y - h - PAD && my <= y + PAD;
}

void Pet::poke() {
	if(!can_interact()) return;
	wake();
	vx = 0;
	vy = -traits->jump_speed * JUMP_K;
	state = State::AIR;
	resume = State::IDLE;
	thrown = false;
	Sfx::play(Sfx::Id::PET_HOP, Sfx::body_pitch(type), pan_of(x));
	say((rng() % 2) ? Bubble::NOTE : Bubble::HEART, 60);
}

void Pet::grab(double mx, double my) {
	if(!can_interact()) return;
	wake();
	grab_dx = mx - x;
	grab_dy = my - y;
	last_mx = mx;
	swing = 0;
	vx = vy = 0;
	state = State::HELD;
	Sfx::play(Sfx::Id::PET_GRAB, Sfx::body_pitch(type), pan_of(x));
}

void Pet::drag_to(double mx, double my) {
	if(state != State::HELD) return;
	x = mx - grab_dx;
	y = my - grab_dy;
	// 往右甩 → 身體往左晃（像被拎著的東西有慣性）
	swing = clamp(swing - (mx - last_mx) * 0.03, -0.6, 0.6);
	last_mx = mx;
}

void Pet::throw_with(double tvx, double tvy) {
	if(state != State::HELD) return;
	vx = clamp(tvx, -THROW_MAX, THROW_MAX);
	vy = clamp(tvy, -THROW_MAX, THROW_MAX);
	swing = 0;
	state = State::AIR;
	resume = State::IDLE;
	prev_y = y;
	thrown = true;
}

void Pet::notice(double mx) {
	if(!is_calm()) return;
	wake();
	state = State::IDLE;
	timer = 30;                    // 游標在旁邊的時候一直停著；離開半秒後才繼續
	face_left = mx < x;
	if(!noticed) { say(Bubble::BANG, 40); noticed = true; }
}

void Pet::call_to(double tx) {
	if(!can_interact() || state == State::HELD || state == State::AIR) return;
	if(state == State::CLIMB) return;   // 在梯子上：先爬完
	wake();
	target_x = tx;
	state = State::COME;
}

void Pet::leave() {
	bored = 0;
	if(state == State::CLIMB || state == State::HELD) { state = State::AIR; vx = vy = 0; resume = State::LEAVE; timer = 0; bubble = Bubble::NONE; return; }
	if(state == State::AIR) { resume = State::LEAVE; timer = 0; bubble = Bubble::NONE; return; }   // 落地後再走
	state = State::LEAVE;
	timer = 0;            // 0 = 還在走；走到門口才開始倒數揮手
	bubble = Bubble::NONE;
}

void Pet::wait_at_door(double door_x) {
	x = target_x = door_x;
	state = State::WAIT;
	face_left = true;
	say(Bubble::QUESTION, 120);
}

void Pet::enter(double tx) {
	target_x = tx;
	state = State::ENTER;
	face_left = true;   // 從右邊的門走進來，面向左
}

// ───────────────────────── 跟別隻、跟球 ─────────────────────────

bool Pet::can_greet() const {
	return greet_cd == 0 && (state == State::IDLE || (state == State::WALK && plan == Plan::WANDER));
}

bool Pet::is_sleepy() const {
	return (state == State::IDLE || (state == State::WALK && plan == Plan::WANDER)) && bored >= sleep_at - 240;
}

bool Pet::is_flying_fast() const {
	return state == State::AIR && thrown && std::hypot(vx, vy) > 5;
}

void Pet::greet(double other_x) {
	wake();
	state = State::GREET;
	timer = GREET_FRAMES;
	face_left = other_x < x;
	greet_cd = 900 + std::uniform_int_distribution<int>(0, 900)(rng);   // 15～30 秒內不會再跟人打招呼
	say((rng() % 2) ? Bubble::NOTE : Bubble::HEART, GREET_FRAMES);
}

void Pet::knock(double dir) {
	if(state == State::HELD || state == State::CLIMB || !can_interact()) return;
	wake();
	vx = dir * 2.5;
	vy = -5.5;
	state = State::AIR;
	resume = State::IDLE;
	thrown = false;
	say(Bubble::BANG, 45);
}

void Pet::bounce_off(double dir) {
	vx = dir * std::max(1.5, std::fabs(vx) * 0.4);
	thrown = false;   // 撞過一次就不會再把別人撞開
}

void Pet::chase_ball(int idx) {
	if(!(state == State::IDLE || (state == State::WALK && plan == Plan::WANDER))) return;
	wake();
	go(Plan::BALL, x, idx);
}

void Pet::kicked() {
	if(state == State::WALK && plan == Plan::BALL) {
		state = State::IDLE;
		timer = std::uniform_int_distribution<int>(30, 90)(rng);
	}
	if(rng() % 3 == 0) say(Bubble::NOTE, 40);
}

void Pet::sleep_beside(double tx, bool fl) {
	if(!(state == State::IDLE || (state == State::WALK && plan == Plan::WANDER))) return;
	sleep_face = fl;
	go(Plan::SLEEP_NEAR, tx);
}

// ───────────────────────── 畫 ─────────────────────────

void Pet::draw(bool selected) const {
	// 1. 身體：縮放軸心在腳底中央，壓扁時腳才會貼著地
	double sx = 1, sy = 1, angle = 0, oy = 0;
	switch(state) {
		case State::WALK: case State::COME: case State::LEAVE: case State::ENTER:
			if(state != State::LEAVE || timer == 0) {
				angle = std::sin(walk_phase) * 0.08;
				oy = -std::fabs(std::sin(walk_phase)) * 3;
			}
			break;
		case State::SLEEP:
			angle = 0.12;                                 // 歪著頭睡
			sy += std::sin(frame * 0.05) * 0.04;          // 慢慢的呼吸
			break;
		case State::AIR: {
			const double stretch = clamp(-vy * 0.015, -0.15, 0.2);
			sy += stretch;  sx -= stretch * 0.5;
			angle = clamp(vx * 0.03, -0.5, 0.5);          // 被丟出去：往飛的方向倒
			break;
		}
		case State::HELD:
			angle = swing;
			sy += 0.05;  sx -= 0.03;                      // 被拎起來：拉長一點
			break;
		case State::CLIMB:
			angle = std::sin(walk_phase) * 0.12;          // 爬的時候左右晃
			break;
		case State::GREET: {
			// 前半段跳一下（往上 10 px 再落下），後半段站著
			const double p = 1.0 - static_cast<double>(timer) / GREET_FRAMES;
			if(p < 0.5) oy = -std::sin(p * 2 * PI) * 10;
			break;
		}
		default:
			sy += std::sin(frame * 0.08) * 0.03;          // 待機呼吸
			break;
	}
	if(squash > 0) {
		const double k = 0.2 * squash / SQUASH_FRAMES;
		sy -= k;  sx += k;
	}

	// 選中的那隻：腳下用紅筆畫一個圈（跟換裝選單同一支筆），頭上一個小箭頭
	if(selected) {
		al_draw_ellipse(x, y + 4, w * 0.55, 9, RedPen::color(), 3);
		const float ax = x, ay = top() - 14 + std::sin(frame * 0.12) * 3;
		al_draw_filled_triangle(ax - 7, ay - 10, ax + 7, ay - 10, ax, ay, RedPen::color());
	}

	ALLEGRO_BITMAP *bmp = doodle->get_bitmap(Doodle::boil_frame(frame));
	const int flip = face_left ? ALLEGRO_FLIP_HORIZONTAL : 0;
	// 圖片本身是 BAKE 倍大：軸心 ×BAKE、縮放 ÷BAKE（跟 Player 一樣）
	al_draw_scaled_rotated_bitmap(bmp, w * Doodle::BAKE / 2, h * Doodle::BAKE, x, y + oy,
		sx / Doodle::BAKE, sy / Doodle::BAKE, angle, flip);

	// 2. 在門口揮手：身體旁邊一隻手上下擺
	if(state == State::LEAVE && timer > 0) {
		const double side = face_left ? -1 : 1;
		const double sx0 = x + side * w * 0.45, sy0 = y - h * 0.55;
		const double a = -1.1 + std::sin(frame * 0.4) * 0.5;   // 往上舉、左右擺
		const double ex = sx0 + side * std::cos(a) * 20, ey = sy0 + std::sin(a) * 20;
		al_draw_line(sx0, sy0, ex, ey, pencil(), 3);
		al_draw_circle(ex, ey, 4, pencil(), 2);
	}

	draw_bubble();
}

void Pet::draw_bubble() const {
	if(bubble == Bubble::NONE) return;
	FontCenter *FC = FontCenter::get_instance();
	// 沒有對話框（v2）：符號自己淡入、慢慢往上飄、最後淡出。最濃也只到 0.8，「淺淺的」
	const int elapsed = bubble_life - bubble_timer;
	const float a = 0.8f * std::min(1.0f, elapsed / 10.0f) * std::min(1.0f, bubble_timer / 18.0f);
	const float rise = std::min(16.0f, elapsed * 0.35f);
	const float bx = x + (face_left ? -1 : 1) * w * 0.25f;
	const float by = top() - 20 - rise;
	const ALLEGRO_COLOR ink = faded(0.22f, 0.22f, 0.22f, a);

	switch(bubble) {
		case Bubble::NOTE:   // ♪：圓頭 + 直線 + 小旗子
			al_draw_filled_ellipse(bx - 5, by + 7, 6, 4.5f, ink);
			al_draw_line(bx + 0.5f, by + 7, bx + 0.5f, by - 10, ink, 2.5f);
			al_draw_line(bx + 0.5f, by - 10, bx + 9, by - 4, ink, 3);
			break;
		case Bubble::HEART: {  // 愛心：兩個圓 + 一個倒三角（淡粉紅）
			const ALLEGRO_COLOR pink = faded(0.88f, 0.36f, 0.45f, a);
			al_draw_filled_circle(bx - 5, by - 3, 6, pink);
			al_draw_filled_circle(bx + 5, by - 3, 6, pink);
			al_draw_filled_triangle(bx - 10.8f, by - 0.5f, bx + 10.8f, by - 0.5f, bx, by + 11, pink);
			break;
		}
		case Bubble::BANG:     // 「!」：粗直線 + 一點
			al_draw_line(bx, by - 11, bx, by + 3, ink, 4);
			al_draw_filled_circle(bx, by + 9, 2.5f, ink);
			break;
		case Bubble::QUESTION:
			Text::draw(FC->caviar_dreams[FontSize::MEDIUM], ink, bx, by - 16, ALLEGRO_ALIGN_CENTRE, "?");
			break;
		case Bubble::ZZZ: {
			// 三個 z 輪流從頭上飄出來：每個 z 有自己的「年紀」，邊飄邊變大、先變濃再變淡
			const float base = std::min(1.0f, elapsed / 20.0f);   // 剛睡著時慢慢出現
			for(int k = 0; k < 3; ++k) {
				const float ph = ((frame + k * 40) % 120) / 120.0f;   // 0 → 1
				const float za = 0.7f * base * std::sin(ph * static_cast<float>(PI));
				const ALLEGRO_FONT *font = ph < 0.5f ? FC->courier_new[FontSize::SMALL] : FC->courier_new[FontSize::MEDIUM];
				Text::draw(font, faded(0.22f, 0.22f, 0.22f, za), x + w * 0.2f + ph * 22, top() - 6 - ph * 40,
					ALLEGRO_ALIGN_LEFT, ph < 0.5f ? "z" : "Z");
			}
			break;
		}
		case Bubble::NONE: break;
	}
}
