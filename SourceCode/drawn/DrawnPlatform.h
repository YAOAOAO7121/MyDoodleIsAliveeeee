#ifndef DRAWNPLATFORM_H_INCLUDED
#define DRAWNPLATFORM_H_INCLUDED

#include "DrawnObject.h"

/**
 * 畫出來的平台：單向平台，從上面掉下來可以站住，從下面往上跳會穿過去。
 */
class DrawnPlatform : public DrawnObject
{
public:
	explicit DrawnPlatform(const std::vector<Point> &stroke);
	void on_player(Player &p) override;
	bool can_block() const override { return true; }   // 可以擋一擊
};

#endif