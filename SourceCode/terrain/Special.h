#ifndef SPECIAL_H_INCLUDED
#define SPECIAL_H_INCLUDED

#include "Block.h"

/**
 * 特殊地形（12/21 第 13 步）：讓「換對體型、畫對東西」才過得去的地形。
 * 地圖字元：X 禁畫區、D 草稿牆、L 考卷夾縫、Y 閘門、T 開關（% 是 Boss 會劃掉的地板，用 Block 就夠了）
 *
 * 為什麼草稿牆、夾縫、閘門都繼承 Block？
 *   它們「擋住主角」的方式跟方塊一模一樣（從上面站、從下面撞頭、從側面推出去），
 *   Block::on_player 已經寫好了，直接沿用；子類別只要寫「什麼時候不擋」和「長什麼樣子」。
 * 禁畫區和開關不擋人，就直接繼承 Terrain。
 *
 * 每種地形只回答 Terrain 問它的問題（is_floor、blocks_bullets、on_impact……），
 * OperationCenter、畫的球、敵人都不用知道「這是哪一種地形」—— 跟敵人的多型同一招。
 */

// X 禁畫區：一片塗了立可白、亮亮的地方。筆畫碰到就作廢（炭粉退還），
// 逼玩家換個畫法：在外面畫彈簧跳過去、在外面丟保齡球滾進去……
class NoDrawZone : public Terrain
{
public:
	NoDrawZone(double left, double top, double right, double bottom) : Terrain(left, top, right, bottom) {}
	void on_player(Player &) override {}
	bool is_solid() const override { return false; }
	bool is_floor() const override { return false; }
	bool forbids_drawing() const override { return true; }
	void warn() override { flash = 12; }
	void tick() override { if(flash > 0) --flash; }
	void draw() override;
private:
	int flash = 0;   // 筆伸進來時亮紅色，還剩幾幀
};

// D 草稿牆：一團塗得很黑的鉛筆草稿。一般墨水彈打上去會彈開，
// 只有「重擊」打得破：COMPLEX 的子彈（傷害 2）打 3 下、畫的保齡球或 BALL 衝撞一下就碎
class DraftWall : public Block
{
public:
	static constexpr int HP = 3;
	DraftWall(double left, double top, double right, double bottom) : Block(left, top, right, bottom, Style::HIDDEN) {}
	bool on_impact(Impact what) override;
	void tick() override;
	void draw() override;
	int get_hp() const { return hp; }
private:
	void smash();
	int hp = HP;
	int tink_cooldown = 0;   // 一般子彈彈開的「叮」：連射時不要每發都響
	int shake = 0;           // 被打到時抖一下
};

// L 考卷夾縫：一疊考卷。扁扁的 LONG 可以從紙縫中間滑過去，其他體型撞到就跟牆一樣。
// 子彈可以穿過（不然 LONG 在夾縫裡面射擊，子彈一出生就被擋掉）
class PaperSlit : public Block
{
public:
	PaperSlit(double left, double top, double right, double bottom) : Block(left, top, right, bottom, Style::HIDDEN) {}
	void on_player(Player &p) override;
	bool blocks_bullets() const override { return false; }
	void tick() override { if(hint_cooldown > 0) --hint_cooldown; if(glow > 0) --glow; }
	void draw() override;
private:
	int hint_cooldown = 0;   // 「LONG ONLY!」多久才能再跳一次
	int glow = 0;            // LONG 正在穿過：紙縫微微發亮
};

// Y 閘門：一片鎖起來的紙板。同一組（group）的開關被打勾，就往上捲起來、消失
class Gate : public Block
{
public:
	static constexpr int OPEN_FRAMES = 40;   // 捲起來的動畫要幾幀
	Gate(double left, double top, double right, double bottom, int group)
		: Block(left, top, right, bottom, Style::HIDDEN), group(group) {}
	void on_player(Player &p) override { if(opening == 0) Block::on_player(p); }   // 開始打開就不擋了
	bool is_solid() const override { return opening == 0; }
	bool is_floor() const override { return opening == 0; }
	void on_signal(int g) override;
	void tick() override;
	void draw() override;
	bool is_open() const { return opening > 0; }
private:
	int group;
	int opening = 0;   // 0 = 關著；之後每幀 +1，到 OPEN_FRAMES 就從場上拿掉
};

// T 開關：考卷上的一個空格「(   )」。子彈打不動，要用畫的球、BALL 衝撞、或把敵人彈飛去撞它，
// 撞到就被紅筆打勾，同一組的閘門打開。開了就一直開著
class Switch : public Terrain
{
public:
	// (gate_x, gate_y)：它控制的閘門在哪（畫一條虛線連過去，玩家才知道按了會開哪裡）
	Switch(double left, double top, double right, double bottom, int group, double gate_x, double gate_y)
		: Terrain(left, top, right, bottom), group(group), gate_x(gate_x), gate_y(gate_y) {}
	void on_player(Player &) override {}
	bool is_solid() const override { return false; }
	bool is_floor() const override { return false; }
	bool on_impact(Impact what) override;
	void tick() override { if(pressed > 0) ++pressed; }
	void draw() override;
	bool is_pressed() const { return pressed > 0; }
private:
	int group;
	double gate_x, gate_y;
	int pressed = 0;   // 0 = 還沒按；之後每幀 +1（打勾動畫、虛線變紅再淡掉）
};

#endif
