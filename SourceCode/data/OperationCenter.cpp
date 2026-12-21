#include "OperationCenter.h"
#include "DataCenter.h"
#include "../projectile/InkBullet.h"
#include "../enemy/Enemy.h"
#include "../player/Player.h"
#include <algorithm>
#include "../drawn/DrawnObject.h"
#include "../item/Item.h"
#include "../effect/Burst.h"
#include "../effect/Juice.h"
#include "../audio/Sfx.h"
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr int BOMB_FLASH_FRAMES = 20;   // 炸彈白光持續幾幀（1/3 秒）
	constexpr int ITEM_SCORE = 50;          // 撿一個道具加幾分
	constexpr int HEAVY_DAMAGE = 2;         // 子彈傷害到這麼多算「重擊」（COMPLEX）：打得裂草稿牆
	constexpr int DASH_DAMAGE  = 1;         // BALL 衝撞撞到敵人扣幾血
	constexpr double DASH_LAUNCH_VX = 7, DASH_LAUNCH_VY = -9;   // 衝撞把敵人撞飛的速度
}

void OperationCenter::update() {
	// 順序：先全部移動 → 再判斷碰撞 → 最後統一清除
	// 地形放最前面：主角這一幀已經移動過了（Game 先呼叫 player->update()），
	// 先把它推回地面上、牆外面，之後主角跟敵人、平台的判斷才會用到正確的位置
	_update_terrain();
	_update_ink_bullets();
	_update_enemies();
	_update_bullet_enemy();
	_update_drawn();
	_update_player_enemy();
	_update_items();
	_update_corpses();
	Burst::update();   // 碎片、PERFECT! 這些純畫面效果
	_remove_dead();
}

void OperationCenter::_update_terrain() {
	DataCenter *DC = DataCenter::get_instance();
	Player *p = DC->player.get();
	for(auto &t : DC->terrain) {
		if(t->is_removed()) continue;   // 這一幀已經碎掉／打開的，最後才刪，這裡先跳過
		t->tick();                      // 動畫、冷卻（閘門捲起來、草稿牆抖一下……）
		if(p) {
			// BALL 衝撞：要在「被牆擋住」之前先撞，草稿牆才有機會先碎掉，主角不會被推回去
			// 往衝的方向多探 6 px：剛好貼著牆的那一幀也算撞到
			if(p->is_dashing()) {
				const double probe = 6 * p->dash_dir();
				if(t->overlaps(p->left() + std::min(0.0, probe), p->top(), p->right() + std::max(0.0, probe), p->bottom() - 1))
					t->on_impact(Terrain::Impact::DASH);
			}
			if(!t->is_removed()) t->on_player(*p);   // 多型：地面、方塊、平台各自決定
		}
		// 擋子彈的地形：打到就消失，不能隔著牆打敵人。消失之前先告訴地形「被打了」（草稿牆要判斷重擊）
		if(!t->is_removed() && t->blocks_bullets())
			for(auto &b : DC->ink_bullets)
				if(b->is_alive() && !b->handles_terrain() && b->shape->overlap(*t->shape)) {   // 彈跳球自己處理地形
					t->on_impact(b->get_damage() >= HEAVY_DAMAGE ? Terrain::Impact::HEAVY_SHOT : Terrain::Impact::SHOT);
					b->kill();
					Burst::splash(b->shape->center_x(), b->shape->center_y(), -b->get_vx(), -b->get_vy(), 4, 0.5);   // 打在牆上：往回濺一點點
				}
	}
}

void OperationCenter::_update_ink_bullets() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &b : DC->ink_bullets)
		b->update();
}

void OperationCenter::_update_enemies() {
	DataCenter *DC = DataCenter::get_instance();
	// 多型：清單裡存的是 Enemy，但呼叫的是各個子類別自己的 update()
	for(auto &e : DC->enemies)
		e->update();
	// 被彈簧（或 BALL 衝撞）彈飛、還在空中的敵人：撞到開關會按下去（12/21）
	for(auto &e : DC->enemies) {
		if(!e->is_alive() || !e->is_airborne()) continue;
		const Shape &s = *e->shape;
		for(auto &t : DC->terrain)
			if(!t->is_removed() && t->overlaps(s.center_x() - 20, s.center_y() - 20, s.center_x() + 20, s.center_y() + 20))
				t->on_impact(Terrain::Impact::THROWN_ENEMY);
	}
}

void OperationCenter::_update_bullet_enemy() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &b : DC->ink_bullets) {
		if(!b->is_alive()) continue;
		for(auto &e : DC->enemies) {
			if(!e->is_alive() || !b->can_hit(e->get_id())) continue;   // 穿透彈不會打同一隻兩次
			if(b->shape->overlap(*e->shape)) {
				e->hurt_by(b->get_damage(), Enemy::Hit::INK);
				// 打中：墨水往子彈飛的方向噴一把，畫面輕輕震一下（12/21，Proposal：「打中時濺出炭粉特效」）
				// 墨水往「打過來的方向」反濺（往前噴會被深色的敵人擋住看不到），往上一點
				Burst::splash(b->shape->center_x(), b->shape->center_y(), -b->get_vx(), -b->get_vy() - 3, 10, 1.1);
				Burst::spark(b->shape->center_x(), b->shape->center_y());
				Juice::shake(1.5);
				b->on_hit(e->get_id());          // 一般子彈：打中就消失；長槍：還能再穿過幾隻
				if(!b->is_alive()) break;
			}
		}
	}
}

void OperationCenter::_update_player_enemy() {
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player) return;
	Player &p = *DC->player;
	for(auto &e : DC->enemies) {
		if(!e->is_alive() || !p.shape->overlap(*e->shape)) continue;
		if(p.is_dashing() && !e->is_airborne()) {
			// BALL 衝撞：撞到的是敵人倒楣。走路的敵人被撞飛（可能直接飛進坑），撞不飛的（紙飛機、Boss）主角自己彈開
			e->hurt_by(DASH_DAMAGE, Enemy::Hit::DASH);
			Sfx::play_at(Sfx::Id::BALL_KICK, e->shape->center_x(), 0.8f);
			Juice::shake(5);
			Juice::hitstop(3);
			if(e->is_alive() && e->can_launch()) e->launch(DASH_LAUNCH_VX * p.dash_dir(), DASH_LAUNCH_VY);
			else if(e->is_alive())               p.dash_bump();
			continue;   // 衝撞中撞到不會受傷
		}
		if(p.is_dashing()) continue;   // 衝撞中碰到被撞飛、還在空中的敵人：也不受傷
		p.take_damage(e->get_contact_damage());
	}
}

void OperationCenter::_update_drawn() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &d : DC->drawn) {
		d->tick();     // 畫好之後過了幾幀：判斷「完美彈反」用
		d->update();
		// 多型：平台會讓主角站上去，之後的彈簧會把主角彈起來……每種物件自己決定
		if(DC->player && d->is_alive())
			d->on_player(*DC->player);
		// 跟每個敵人互動：牆會擋住敵人、球會砸傷敵人，平台和彈簧什麼都不做（預設）
		for(auto &e : DC->enemies)
			if(d->is_alive() && e->is_alive())
				d->on_enemy(*e);
	}
}

void OperationCenter::_update_items() {
	DataCenter *DC = DataCenter::get_instance();
	if(bomb_flash > 0) --bomb_flash;
	for(auto &it : DC->items) {
		it->update();
		if(it->can_pick() && DC->player && DC->player->shape->overlap(*it->shape)) {
			// 浮空的炭粉罐會一直長回來：不加分，不然站在那邊一直吃就能刷分
			if(!it->is_floating()) DC->score += ITEM_SCORE;
			it->apply();
			if(it->get_type() == ItemType::BOMB) { bomb_flash = BOMB_FLASH_FRAMES; Juice::shake(10); }
		}
	}
}

void OperationCenter::_remove_dead() {
	DataCenter *DC = DataCenter::get_instance();
	// 掉道具放在這裡：敵人不管是被炭粉彈打死、被畫的球砸死、還是被炸彈擦掉，
	// 最後都會經過這裡。寫在一個地方就好，以後多了新的攻擊方式也不會漏掉
	// （而且要在 erase 之前做：刪掉之後就拿不到它死在哪裡了）
	for(auto &e : DC->enemies) {
		if(e->is_alive()) continue;
		DC->score += e->score_value();   // 多型：Boss 回傳的分數比小怪多
		Sfx::play_at(e->death_sound(), e->shape->center_x());   // 多型：Boss 有自己的倒下聲
		if(std::optional<ItemType> drop = Item::roll_drop(rng))
			DC->items.push_back(std::make_unique<Item>(*drop, e->shape->center_x(), e->shape->center_y()));
		// 倒下演出（12/21）：在畫面裡死掉的 → 停格一下、震一下，搬去「屍體」清單被塗掉
		const double cx = e->shape->center_x(), cy = e->shape->center_y();
		const bool on_screen = cx > DC->camera_x - 50 && cx < DC->camera_x + DC->view_w() + 50 &&
		                       cy > DC->camera_y - 50 && cy < DC->camera_y + DC->view_h() + 50;
		if(on_screen) {
			Juice::hitstop(3);
			Juice::shake(4);
		}
		if(e->leaves_corpse() && on_screen)
			corpses.push_back({ std::move(e) });   // 搬走之後 e 變成空的，下面的 erase 會把它清掉
	}
	// erase-remove 慣用法：走訪的過程不改清單，走完才一次刪掉
	auto &bullets = DC->ink_bullets;
	bullets.erase(
		std::remove_if(bullets.begin(), bullets.end(),
			[](const std::unique_ptr<InkBullet> &b) { return !b->is_alive(); }),
		bullets.end());

	auto &enemies = DC->enemies;
	enemies.erase(
		std::remove_if(enemies.begin(), enemies.end(),
			[](const std::unique_ptr<Enemy> &e) { return !e || !e->is_alive(); }),   // !e：已經搬到屍體清單的
		enemies.end());
	
	auto &drawn = DC->drawn;
	drawn.erase(
		std::remove_if(drawn.begin(), drawn.end(),
			[](const std::unique_ptr<DrawnObject> &d) { return !d->is_alive(); }),
		drawn.end());

	auto &items = DC->items;
	items.erase(
		std::remove_if(items.begin(), items.end(),
			[](const std::unique_ptr<Item> &it) { return !it->is_alive(); }),
		items.end());

	// 碎掉的草稿牆、打開的閘門、被劃掉的地板（12/21）
	auto &terrain = DC->terrain;
	terrain.erase(
		std::remove_if(terrain.begin(), terrain.end(),
			[](const std::unique_ptr<Terrain> &t) { return t->is_removed(); }),
		terrain.end());
}

void OperationCenter::clear_level() {
	DataCenter *DC = DataCenter::get_instance();
	DC->ink_bullets.clear();
	DC->enemies.clear();
	DC->drawn.clear();
	DC->terrain.clear();
	DC->items.clear();   // 換關、重來時，上一關掉在地上的道具不能帶過來
	Burst::clear();
	bomb_flash = 0;
	corpses.clear();
}

void OperationCenter::_update_corpses() {
	for(Corpse &c : corpses)
		if(++c.t == CORPSE_FRAMES) {
			// 塗完了：整塊碎成紙屑
			const Enemy &e = *c.e;
			Burst::rubble(e.get_x(), e.get_y(), e.get_x() + e.get_w(), e.get_y() + e.get_h());
		}
	corpses.erase(std::remove_if(corpses.begin(), corpses.end(),
		[](const Corpse &c) { return c.t >= CORPSE_FRAMES; }), corpses.end());
}

void OperationCenter::_draw_corpses() {
	// 先畫牠最後的樣子，再用鉛筆在上面來回亂塗（像寫錯字塗掉）：進度 = 已經塗了幾筆
	for(const Corpse &c : corpses) {
		c.e->draw();
		// 70% 的時間塗完 9 筆，剩下停一下才碎
		Burst::draw_scribble(c.e->get_x() - 4, c.e->get_y() - 4, c.e->get_w() + 8, c.e->get_h() + 8,
		                     (c.t + 1.0) / (CORPSE_FRAMES * 0.7), 9, 4.5f);
	}
}

void OperationCenter::draw() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &t : DC->terrain)   // 地形最先畫，其他東西都疊在它上面
		t->draw();
	for(auto &d : DC->drawn) {
		d->draw_parry_hint();   // 先描淡藍色的光，再畫線條本身，線條才會在光的上面
		d->draw();
		d->draw_birth();        // 剛畫好：金色的光沿著筆跡跑一遍（12/21）
	}
	for(auto &it : DC->items)   // 道具畫在敵人前面：敵人剛死掉時道具才不會被擋住
		it->draw();
	for(auto &e : DC->enemies)
		e->draw();
	_draw_corpses();
	for(auto &b : DC->ink_bullets)
		b->draw();
	Burst::draw();
	_draw_bomb_flash();
}

void OperationCenter::_draw_bomb_flash() {
	if(bomb_flash <= 0) return;
	DataCenter *DC = DataCenter::get_instance();
	// 這裡是世界座標（鏡頭變換之下），所以白光要蓋住「鏡頭看到的範圍」。
	// 越來越淡：剛撿到時最亮，20 幀後消失。預乘 alpha：rgb 也要乘上 a
	const float a = 0.8f * bomb_flash / BOMB_FLASH_FRAMES;
	al_draw_filled_rectangle(DC->camera_x, DC->camera_y,
	                         DC->camera_x + DC->view_w(), DC->camera_y + DC->view_h(),
	                         al_map_rgba_f(a, a, a, a));
}
