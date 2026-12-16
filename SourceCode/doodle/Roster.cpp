#include "Roster.h"

int Roster::add(std::shared_ptr<Doodle> d) {
	if(full() || !d) return -1;
	list.push_back(std::move(d));
	return size() - 1;
}

bool Roster::replace(int i, std::shared_ptr<Doodle> d) {
	if(i <= 0 || i >= size() || !d) return false;   // 0 = 主角，不能換
	list[i] = std::move(d);   // 舊的那隻如果 Player 沒在用，這一行之後就會被刪掉（shared_ptr 計數歸零）
	return true;
}

int Roster::index_of(const Doodle *d) const {
	for(int i = 0; i < size(); ++i)
		if(list[i].get() == d) return i;
	return -1;
}
