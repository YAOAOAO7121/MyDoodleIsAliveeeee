#include "OperationCenter.h"
#include "DataCenter.h"
#include "../projectile/InkBullet.h"
#include "../enemy/Enemy.h"
#include "../player/Player.h"
#include <algorithm>
#include "../drawn/DrawnObject.h"
#include "../item/Item.h"
#include "../effect/Burst.h"
#include "../audio/Sfx.h"
#include <allegro5/allegro_primitives.h>

namespace {
	constexpr int BOMB_FLASH_FRAMES = 20;   // 炸彈白光持續幾幀（1/3 秒）
	constexpr int ITEM_SCORE = 50;          // 撿一個道具加幾分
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
	Burst::update();   // 碎片、PERFECT! 這些純畫面效果
	_remove_dead();
}

void OperationCenter::_update_terrain() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &t : DC->terrain) {
		if(DC->player) t->on_player(*DC->player);   // 多型：地面、方塊、平台各自決定
		// 實心地形擋子彈：打到牆就消失，不能隔著牆打敵人
		if(t->is_solid())
			for(auto &b : DC->ink_bullets)
				if(b->is_alive() && !b->handles_terrain() && b->shape->overlap(*t->shape)) b->kill();   // 彈跳球自己處理地形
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
}

void OperationCenter::_update_bullet_enemy() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &b : DC->ink_bullets) {
		if(!b->is_alive()) continue;
		for(auto &e : DC->enemies) {
			if(!e->is_alive() || !b->can_hit(e->get_id())) continue;   // 穿透彈不會打同一隻兩次
			if(b->shape->overlap(*e->shape)) {
				e->take_damage(b->get_damage());
				b->on_hit(e->get_id());          // 一般子彈：打中就消失；長槍：還能再穿過幾隻
				if(!b->is_alive()) break;
			}
		}
	}
}

void OperationCenter::_update_player_enemy() {
	DataCenter *DC = DataCenter::get_instance();
	if(!DC->player) return;
	for(auto &e : DC->enemies) {
		if(e->is_alive() && DC->player->shape->overlap(*e->shape))
			DC->player->take_damage(e->get_contact_damage());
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
		if(it->is_alive() && DC->player && DC->player->shape->overlap(*it->shape)) {
			it->apply();
			DC->score += ITEM_SCORE;
			if(it->get_type() == ItemType::BOMB) bomb_flash = BOMB_FLASH_FRAMES;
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
			[](const std::unique_ptr<Enemy> &e) { return !e->is_alive(); }),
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
}

void OperationCenter::draw() {
	DataCenter *DC = DataCenter::get_instance();
	for(auto &t : DC->terrain)   // 地形最先畫，其他東西都疊在它上面
		t->draw();
	for(auto &d : DC->drawn) {
		d->draw_parry_hint();   // 先描淡藍色的光，再畫線條本身，線條才會在光的上面
		d->draw();
	}
	for(auto &it : DC->items)   // 道具畫在敵人前面：敵人剛死掉時道具才不會被擋住
		it->draw();
	for(auto &e : DC->enemies)
		e->draw();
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
	                         DC->camera_x + DC->window_width, DC->camera_y + DC->window_height,
	                         al_map_rgba_f(a, a, a, a));
}
