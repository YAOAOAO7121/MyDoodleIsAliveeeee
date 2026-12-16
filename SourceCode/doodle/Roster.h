#ifndef ROSTER_H_INCLUDED
#define ROSTER_H_INCLUDED

#include <memory>
#include <vector>
#include "Doodle.h"

/**
 * 角色收藏：玩家畫過的每一隻角色都留在這裡，換裝站可以隨時換回來。
 * 第 0 隻是開局畫的主角，永遠不會被替換掉。
 *
 * 為什麼用 shared_ptr？同一隻角色同時被兩個地方「擁有」：收藏一定有它，
 * 正在穿的那一隻，Player 手上也有它。用 shared_ptr，兩邊都放手了才會真的刪掉，
 * 不會發生「收藏刪掉了，Player 還拿著懸空指標」的情況。
 *
 * 現在只存在記憶體裡（關掉遊戲就沒了）；之後的「儲存簿」會把它存成檔案。
 */
class Roster
{
public:
	static constexpr int MAX = 6;

	void clear() { list.clear(); }
	int size() const { return static_cast<int>(list.size()); }
	bool full() const { return size() >= MAX; }
	std::shared_ptr<Doodle> at(int i) const { return list.at(i); }

	int add(std::shared_ptr<Doodle> d);              // 加到最後面，回傳它的編號；滿了回傳 -1
	bool replace(int i, std::shared_ptr<Doodle> d);  // 換掉第 i 隻；第 0 隻（主角）不能換，回傳 false
	int index_of(const Doodle *d) const;             // 這隻在收藏裡的編號；不在就回傳 -1

private:
	std::vector<std::shared_ptr<Doodle>> list;
};

#endif
