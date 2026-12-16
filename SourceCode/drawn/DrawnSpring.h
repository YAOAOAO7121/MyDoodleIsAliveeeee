#ifndef DRAWNSPRING_H_INCLUDED
#define DRAWNSPRING_H_INCLUDED

#include "DrawnObject.h"

/**
 * 畫出來的彈簧：主角從上面踩到，就被彈得比平常跳躍更高；彈的瞬間彈簧會壓扁再回彈。
 * （12/15）走路的敵人碰到也會被彈飛：順著牠走過來的方向飛「越過」彈簧，畫在坑邊就能把敵人彈進坑裡。
 */
class DrawnSpring : public DrawnObject
{
public:
	explicit DrawnSpring(const std::vector<Point> &stroke) : DrawnObject(stroke) {}
	void update() override;
	void on_player(Player &p) override;
	void on_enemy(Enemy &e) override;
	void draw() override;
private:
	int squash = 0;   // 壓扁動畫還剩幾幀
};

#endif