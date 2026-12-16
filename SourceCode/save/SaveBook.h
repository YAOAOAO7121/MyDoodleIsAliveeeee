#ifndef SAVEBOOK_H_INCLUDED
#define SAVEBOOK_H_INCLUDED

#include <array>
#include <memory>
#include <string>
#include "../doodle/Doodle.h"

/**
 * 儲存簿：6 格，可以把畫好的角色存進去，下次開遊戲直接挑一隻來玩。
 * 已經解鎖的顏料也一起存在這裡。
 *
 * 存成「文字檔」（fstream），打開就看得懂，壞掉了也能用記事本修：
 *   DOODLEBOOK 1                       ← 檔案格式的版本
 *   PAINTS 3                           ← 解鎖到第幾號顏料
 *   STAGES 4                           ← 玩到第幾關（選關畫面只能選 1 ~ 4）
 *   SLOT 0 64.5 98.3 2                 ← 第 0 格：寬、高、有幾筆
 *   S 1 3 12.0 5.5 30.2 8.1 44.0 9.9   ← 一筆：顏料編號、點數、每個點的 x y
 *   S 0 2 ...
 *
 * 存的是 Doodle 的 local 筆畫（已經縮放成 90 px 的那份），所以讀回來直接 new Doodle 就好，
 * 不用再縮放一次，讀回來的角色跟存進去時一模一樣（形狀辨識的結果也一樣）。
 *
 * 跟 Roster（換裝收藏）的差別：Roster 是「這一局」帶在身上的角色，只在記憶體裡；
 * SaveBook 是存在硬碟上的「作品集」，關掉遊戲還在。
 */
class SaveBook
{
public:
	static constexpr int SLOTS = 6;
	static constexpr const char *PATH = "./doodlebook.txt";   // 放在 SourceCode 資料夾，跟 game.exe 同一層

	// 讀檔：讀不到（第一次玩）就是空的儲存簿，不算錯。也會順便設定已解鎖的顏料
	void load(const std::string &path = PATH);
	bool save(const std::string &path = PATH) const;   // 寫檔失敗回傳 false

	std::shared_ptr<Doodle> at(int i) const { return slots.at(i); }
	bool empty(int i) const { return !slots.at(i); }
	void put(int i, std::shared_ptr<Doodle> d) { slots.at(i) = std::move(d); }
	void erase(int i) { slots.at(i).reset(); }
	int first_empty() const;                           // 第一個空格；全滿回傳 -1
	// 自動存：畫好一隻就呼叫。已經在儲存簿裡（從儲存簿挑出來的）就不重複存；
	// 有空格放第一個空格；滿了就擠掉第 0 格（最舊的），其他往前移一格，新的放最後。回傳放在第幾格
	int auto_add(std::shared_ptr<Doodle> d);

	// 關卡進度：玩到第幾關（1 = 只有第 1 關）。選關畫面只能選這一關以前的
	int stages() const { return stages_unlocked; }
	void unlock_stage(int n) { if(n > stages_unlocked) stages_unlocked = n; }

private:
	// shared_ptr：從儲存簿挑一隻來玩時，Player 和 Roster 也會拿著同一隻
	std::array<std::shared_ptr<Doodle>, SLOTS> slots;
	int stages_unlocked = 1;
};

#endif
