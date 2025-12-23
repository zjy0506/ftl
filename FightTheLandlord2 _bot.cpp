
#include <iostream>
#include <set>
#include <string>
#include <cassert>
#include <cstring> // 注意memset是cstring里的
#include <algorithm>
#include <cmath>
#include "jsoncpp/json.h" // 在平台上，C++编译时默认包含此库

using std::set;
using std::sort;
using std::string;
using std::unique;
using std::vector;

constexpr int PLAYER_COUNT = 3;

enum class Stage
{
	BIDDING, // 叫分阶段
	PLAYING	 // 打牌阶段
};

enum class CardComboType
{
	PASS,		// 过
	SINGLE,		// 单张
	PAIR,		// 对子
	STRAIGHT,	// 顺子
	STRAIGHT2,	// 双顺
	TRIPLET,	// 三条
	TRIPLET1,	// 三带一
	TRIPLET2,	// 三带二
	BOMB,		// 炸弹
	QUADRUPLE2, // 四带二（只）
	QUADRUPLE4, // 四带二（对）
	PLANE,		// 飞机
	PLANE1,		// 飞机带小翼
	PLANE2,		// 飞机带大翼
	SSHUTTLE,	// 航天飞机
	SSHUTTLE2,	// 航天飞机带小翼
	SSHUTTLE4,	// 航天飞机带大翼
	ROCKET,		// 火箭
	INVALID		// 非法牌型
};

int cardComboScores[] = {
	0,	// 过
	1,	// 单张
	2,	// 对子
	6,	// 顺子
	6,	// 双顺
	4,	// 三条
	4,	// 三带一
	4,	// 三带二
	10, // 炸弹
	8,	// 四带二（只）
	8,	// 四带二（对）
	8,	// 飞机
	8,	// 飞机带小翼
	8,	// 飞机带大翼
	10, // 航天飞机（需要特判：二连为10分，多连为20分）
	10, // 航天飞机带小翼
	10, // 航天飞机带大翼
	16, // 火箭
	0	// 非法牌型
};

#ifndef _BOTZONE_ONLINE
string cardComboStrings[] = {
	"PASS",
	"SINGLE",
	"PAIR",
	"STRAIGHT",
	"STRAIGHT2",
	"TRIPLET",
	"TRIPLET1",
	"TRIPLET2",
	"BOMB",
	"QUADRUPLE2",
	"QUADRUPLE4",
	"PLANE",
	"PLANE1",
	"PLANE2",
	"SSHUTTLE",
	"SSHUTTLE2",
	"SSHUTTLE4",
	"ROCKET",
	"INVALID" };
#endif

// 用0~53这54个整数表示唯一的一张牌
using Card = short;
constexpr Card card_joker = 52;
constexpr Card card_JOKER = 53;

// 除了用0~53这54个整数表示唯一的牌，
// 这里还用另一种序号表示牌的大小（不管花色），以便比较，称作等级（Level）
// 对应关系如下：
// 3 4 5 6 7 8 9 10	J Q K	A	2	小王	大王
// 0 1 2 3 4 5 6 7	8 9 10	11	12	13	14
using Level = short;
constexpr Level MAX_LEVEL = 15;
constexpr Level MAX_STRAIGHT_LEVEL = 11;
constexpr Level level_joker = 13;
constexpr Level level_JOKER = 14;

/**
* 将Card变成Level
*/
constexpr Level card2level(Card card)
{
	return card / 4 + card / 53;
}

// 牌的组合，用于计算牌型
struct CardCombo
{
	// 表示同等级的牌有多少张
	// 会按个数从大到小、等级从大到小排序
	struct CardPack
	{
		Level level;
		short count;

		bool operator<(const CardPack& b) const
		{
			if (count == b.count)
				return level > b.level;
			return count > b.count;
		}
	};
	vector<Card> cards;		 // 原始的牌，未排序
	vector<CardPack> packs;	 // 按数目和大小排序的牌种
	CardComboType comboType; // 算出的牌型
	Level comboLevel = 0;	 // 算出的大小序

	/**
						  * 检查个数最多的CardPack递减了几个
						  */
	int findMaxSeq() const
	{
		for (unsigned c = 1; c < packs.size(); c++)
			if (packs[c].count != packs[0].count ||
				packs[c].level != packs[c - 1].level - 1)
				return c;
		return packs.size();
	}

	/**
	* 这个牌型最后算总分的时候的权重
	*/
	int getWeight() const
	{
		if (comboType == CardComboType::SSHUTTLE ||
			comboType == CardComboType::SSHUTTLE2 ||
			comboType == CardComboType::SSHUTTLE4)
			return cardComboScores[(int)comboType] + (findMaxSeq() > 2) * 10;
		return cardComboScores[(int)comboType];
	}

	// 创建一个空牌组
	CardCombo() : comboType(CardComboType::PASS) {}

	/**
	* 通过Card（即short）类型的迭代器创建一个牌型
	* 并计算出牌型和大小序等
	* 假设输入没有重复数字（即重复的Card）
	*/
	template <typename CARD_ITERATOR>
	CardCombo(CARD_ITERATOR begin, CARD_ITERATOR end)
	{
		// 特判：空
		if (begin == end)
		{
			comboType = CardComboType::PASS;
			return;
		}

		// 每种牌有多少个
		short counts[MAX_LEVEL + 1] = {};

		// 同种牌的张数（有多少个单张、对子、三条、四条）
		short countOfCount[5] = {};

		cards = vector<Card>(begin, end);
		for (Card c : cards)
			counts[card2level(c)]++;
		for (Level l = 0; l <= MAX_LEVEL; l++)
			if (counts[l])
			{
				packs.push_back(CardPack{ l, counts[l] });
				countOfCount[counts[l]]++;
			}
		sort(packs.begin(), packs.end());

		// 用最多的那种牌总是可以比较大小的
		comboLevel = packs[0].level;

		// 计算牌型
		// 按照 同种牌的张数 有几种 进行分类
		vector<int> kindOfCountOfCount;
		for (int i = 0; i <= 4; i++)
			if (countOfCount[i])
				kindOfCountOfCount.push_back(i);
		sort(kindOfCountOfCount.begin(), kindOfCountOfCount.end());

		int curr, lesser;

		switch (kindOfCountOfCount.size())
		{
		case 1: // 只有一类牌
			curr = countOfCount[kindOfCountOfCount[0]];
			switch (kindOfCountOfCount[0])
			{
			case 1:
				// 只有若干单张
				if (curr == 1)
				{
					comboType = CardComboType::SINGLE;
					return;
				}
				if (curr == 2 && packs[1].level == level_joker)
				{
					comboType = CardComboType::ROCKET;
					return;
				}
				if (curr >= 5 && findMaxSeq() == curr &&
					packs.begin()->level <= MAX_STRAIGHT_LEVEL)
				{
					comboType = CardComboType::STRAIGHT;
					return;
				}
				break;
			case 2:
				// 只有若干对子
				if (curr == 1)
				{
					comboType = CardComboType::PAIR;
					return;
				}
				if (curr >= 3 && findMaxSeq() == curr &&
					packs.begin()->level <= MAX_STRAIGHT_LEVEL)
				{
					comboType = CardComboType::STRAIGHT2;
					return;
				}
				break;
			case 3:
				// 只有若干三条
				if (curr == 1)
				{
					comboType = CardComboType::TRIPLET;
					return;
				}
				if (findMaxSeq() == curr &&
					packs.begin()->level <= MAX_STRAIGHT_LEVEL)
				{
					comboType = CardComboType::PLANE;
					return;
				}
				break;
			case 4:
				// 只有若干四条
				if (curr == 1)
				{
					comboType = CardComboType::BOMB;
					return;
				}
				if (findMaxSeq() == curr &&
					packs.begin()->level <= MAX_STRAIGHT_LEVEL)
				{
					comboType = CardComboType::SSHUTTLE;
					return;
				}
			}
			break;
		case 2: // 有两类牌
			curr = countOfCount[kindOfCountOfCount[1]];
			lesser = countOfCount[kindOfCountOfCount[0]];
			if (kindOfCountOfCount[1] == 3)
			{
				// 三条带？
				if (kindOfCountOfCount[0] == 1)
				{
					// 三带一
					if (curr == 1 && lesser == 1)
					{
						comboType = CardComboType::TRIPLET1;
						return;
					}
					if (findMaxSeq() == curr && lesser == curr &&
						packs.begin()->level <= MAX_STRAIGHT_LEVEL)
					{
						comboType = CardComboType::PLANE1;
						return;
					}
				}
				if (kindOfCountOfCount[0] == 2)
				{
					// 三带二
					if (curr == 1 && lesser == 1)
					{
						comboType = CardComboType::TRIPLET2;
						return;
					}
					if (findMaxSeq() == curr && lesser == curr &&
						packs.begin()->level <= MAX_STRAIGHT_LEVEL)
					{
						comboType = CardComboType::PLANE2;
						return;
					}
				}
			}
			if (kindOfCountOfCount[1] == 4)
			{
				// 四条带？
				if (kindOfCountOfCount[0] == 1)
				{
					// 四条带两只 * n
					if (curr == 1 && lesser == 2)
					{
						comboType = CardComboType::QUADRUPLE2;
						return;
					}
					if (findMaxSeq() == curr && lesser == curr * 2 &&
						packs.begin()->level <= MAX_STRAIGHT_LEVEL)
					{
						comboType = CardComboType::SSHUTTLE2;
						return;
					}
				}
				if (kindOfCountOfCount[0] == 2)
				{
					// 四条带两对 * n
					if (curr == 1 && lesser == 2)
					{
						comboType = CardComboType::QUADRUPLE4;
						return;
					}
					if (findMaxSeq() == curr && lesser == curr * 2 &&
						packs.begin()->level <= MAX_STRAIGHT_LEVEL)
					{
						comboType = CardComboType::SSHUTTLE4;
						return;
					}
				}
			}
		}

		comboType = CardComboType::INVALID;
	}

	/**
	* 判断指定牌组能否大过当前牌组（这个函数不考虑过牌的情况！）
	*/
	bool canBeBeatenBy(const CardCombo& b) const
	{
		if (comboType == CardComboType::INVALID || b.comboType == CardComboType::INVALID)
			return false;
		if (b.comboType == CardComboType::ROCKET)
			return true;
		if (b.comboType == CardComboType::BOMB)
			switch (comboType)
			{
			case CardComboType::ROCKET:
				return false;
			case CardComboType::BOMB:
				return b.comboLevel > comboLevel;
			default:
				return true;
			}
		return b.comboType == comboType && b.cards.size() == cards.size() && b.comboLevel > comboLevel;
	}

	/**
	* 从指定手牌中寻找第一个能大过当前牌组的牌组
	* 如果随便出的话只出第一张
	* 如果不存在则返回一个PASS的牌组
	*/
	template <typename CARD_ITERATOR>
	CardCombo findFirstValid(CARD_ITERATOR begin, CARD_ITERATOR end) const
	{
		if (comboType == CardComboType::PASS) // 如果不需要大过谁，只需要随便出
		{
			CARD_ITERATOR second = begin;
			second++;
			return CardCombo(begin, second); // 那么就出第一张牌……
		}

		// 然后先看一下是不是火箭，是的话就过
		if (comboType == CardComboType::ROCKET)
			return CardCombo();

		// 现在打算从手牌中凑出同牌型的牌
		auto deck = vector<Card>(begin, end); // 手牌
		short counts[MAX_LEVEL + 1] = {};

		unsigned short kindCount = 0;

		// 先数一下手牌里每种牌有多少个
		for (Card c : deck)
			counts[card2level(c)]++;

		// 手牌如果不够用，直接不用凑了，看看能不能炸吧
		if (deck.size() < cards.size())
			goto failure;

		// 再数一下手牌里有多少种牌
		for (short c : counts)
			if (c)
				kindCount++;

		// 否则不断增大当前牌组的主牌，看看能不能找到匹配的牌组
		{
			// 开始增大主牌
			int mainPackCount = findMaxSeq();
			bool isSequential =
				comboType == CardComboType::STRAIGHT ||
				comboType == CardComboType::STRAIGHT2 ||
				comboType == CardComboType::PLANE ||
				comboType == CardComboType::PLANE1 ||
				comboType == CardComboType::PLANE2 ||
				comboType == CardComboType::SSHUTTLE ||
				comboType == CardComboType::SSHUTTLE2 ||
				comboType == CardComboType::SSHUTTLE4;
			for (Level i = 1;; i++) // 增大多少
			{
				for (int j = 0; j < mainPackCount; j++)
				{
					int level = packs[j].level + i;

					// 各种连续牌型的主牌不能到2，非连续牌型的主牌不能到小王，单张的主牌不能超过大王
					if ((comboType == CardComboType::SINGLE && level > MAX_LEVEL) ||
						(isSequential && level > MAX_STRAIGHT_LEVEL) ||
						(comboType != CardComboType::SINGLE && !isSequential && level >= level_joker))
						goto failure;

					// 如果手牌中这种牌不够，就不用继续增了
					if (counts[level] < packs[j].count)
						goto next;
				}

				{
					// 找到了合适的主牌，那么从牌呢？
					// 如果手牌的种类数不够，那从牌的种类数就不够，也不行
					if (kindCount < packs.size())
						continue;

					// 好终于可以了
					// 计算每种牌的要求数目吧
					short requiredCounts[MAX_LEVEL + 1] = {};
					for (int j = 0; j < mainPackCount; j++)
						requiredCounts[packs[j].level + i] = packs[j].count;
					for (unsigned j = mainPackCount; j < packs.size(); j++)
					{
						Level k;
						for (k = 0; k <= MAX_LEVEL; k++)
						{
							if (requiredCounts[k] || counts[k] < packs[j].count)
								continue;
							requiredCounts[k] = packs[j].count;
							break;
						}
						if (k == MAX_LEVEL + 1) // 如果是都不符合要求……就不行了
							goto next;
					}

					// 开始产生解
					vector<Card> solve;
					for (Card c : deck)
					{
						Level level = card2level(c);
						if (requiredCounts[level])
						{
							solve.push_back(c);
							requiredCounts[level]--;
						}
					}
					return CardCombo(solve.begin(), solve.end());
				}

			next:; // 再增大
			}
		}

	failure:
		// 实在找不到啊
		// 最后看一下能不能炸吧

		for (Level i = 0; i < level_joker; i++)
			if (counts[i] == 4 && (comboType != CardComboType::BOMB || i > packs[0].level)) // 如果对方是炸弹，能炸的过才行
			{
				// 还真可以啊……
				Card bomb[] = { Card(i * 4), Card(i * 4 + 1), Card(i * 4 + 2), Card(i * 4 + 3) };
				return CardCombo(bomb, bomb + 4);
			}

		// 有没有火箭？
		if (counts[level_joker] + counts[level_JOKER] == 2)
		{
			Card rocket[] = { card_joker, card_JOKER };
			return CardCombo(rocket, rocket + 2);
		}

		// ……
		return CardCombo();
	}

	void debugPrint()
	{
#ifndef _BOTZONE_ONLINE
		std::cout << "【" << cardComboStrings[(int)comboType] << "共" << cards.size() << "张，大小序" << comboLevel << "】";
#endif
	}
};

/* 状态 */

// 我的牌有哪些
set<Card> myCards;

// 地主明示的牌有哪些
set<Card> landlordPublicCards;

// 大家从最开始到现在都出过什么
vector<vector<Card>> whatTheyPlayed[PLAYER_COUNT];

// 当前要出的牌需要大过谁
CardCombo lastValidCombo;

// 大家还剩多少牌
short cardRemaining[PLAYER_COUNT] = { 17, 17, 17 };

// 我是几号玩家（0-地主，1-农民甲，2-农民乙）
int myPosition;

// 地主位置
int landlordPosition = -1;

// 地主叫分
int landlordBid = -1;

// 阶段
Stage stage = Stage::BIDDING;

// 自己的第一回合收到的叫分决策
vector<int> bidInput;

// =============== 记牌器系统 ===============

// 牌的概率分布：每个玩家持有每张牌的概率 [玩家][牌]
double cardProbability[PLAYER_COUNT][54];

// 每张牌的实际拥有者（-1表示未知，0-2表示玩家编号）
short cardOwner[54];

// 对手行为特征统计
struct PlayerProfile {
	int totalActions;        // 总行动次数
	int passCount;           // 过牌次数
	int bombUsed;            // 使用炸弹次数
	int aggressivePlay;      // 激进出牌次数（出大牌）
	int conservativePlay;    // 保守出牌次数（出小牌）
	double avgPlayedCards;   // 平均每次出牌张数

	PlayerProfile() : totalActions(0), passCount(0), bombUsed(0),
		aggressivePlay(0), conservativePlay(0), avgPlayedCards(0.0) {}

	// 计算激进度（0-1，越高越激进）
	double getAggressiveness() const {
		if (totalActions == 0) return 0.5;
		double passRate = (double)passCount / totalActions;
		double aggressiveRate = (double)aggressivePlay / (totalActions - passCount + 1);
		return (1.0 - passRate) * 0.6 + aggressiveRate * 0.4;
	}

	// 判断玩家类型
	const char* getPlayerType() const {
		double agg = getAggressiveness();
		if (agg > 0.7) return "激进型";
		if (agg > 0.4) return "理性型";
		return "保守型";
	}
};

PlayerProfile playerProfiles[PLAYER_COUNT];

// =============== 记牌器核心类 ===============
class CardTracker {
public:
	// 初始化记牌器
	static void initialize() {
		// 初始化所有牌为未知拥有者
		for (int i = 0; i < 54; i++) {
			cardOwner[i] = -1;
		}

		// 初始化概率分布（均匀分布）
		for (int player = 0; player < PLAYER_COUNT; player++) {
			for (int card = 0; card < 54; card++) {
				cardProbability[player][card] = 0.0;
			}
		}

		// 重置玩家行为统计
		for (int i = 0; i < PLAYER_COUNT; i++) {
			playerProfiles[i] = PlayerProfile();
		}
	}

	// 标记自己的手牌
	static void markMyCards(const set<Card>& cards) {
		for (Card c : cards) {
			cardOwner[c] = myPosition;
			cardProbability[myPosition][c] = 1.0;
			// 其他玩家持有该牌的概率为0
			for (int p = 0; p < PLAYER_COUNT; p++) {
				if (p != myPosition) {
					cardProbability[p][c] = 0.0;
				}
			}
		}
	}

	// 标记地主公开牌
	static void markLandlordPublicCards(const set<Card>& cards) {
		for (Card c : cards) {
			cardOwner[c] = landlordPosition;
			cardProbability[landlordPosition][c] = 1.0;
			for (int p = 0; p < PLAYER_COUNT; p++) {
				if (p != landlordPosition) {
					cardProbability[p][c] = 0.0;
				}
			}
		}
	}

	// 更新玩家出牌信息
	static void updatePlayedCards(int player, const vector<Card>& cards) {
		// 标记已出的牌
		for (Card c : cards) {
			cardOwner[c] = player;
			cardProbability[player][c] = 1.0;
			for (int p = 0; p < PLAYER_COUNT; p++) {
				if (p != player) {
					cardProbability[p][c] = 0.0;
				}
			}
		}

		// 更新玩家行为统计
		if (cards.empty()) {
			// 过牌
			playerProfiles[player].passCount++;
		}
		else {
			// 出牌
			CardCombo combo(cards.begin(), cards.end());

			// 统计出牌张数
			double oldAvg = playerProfiles[player].avgPlayedCards;
			int oldCount = playerProfiles[player].totalActions - playerProfiles[player].passCount;
			playerProfiles[player].avgPlayedCards =
				(oldAvg * oldCount + cards.size()) / (oldCount + 1);

			// 判断是否激进/保守
			if (combo.comboType == CardComboType::BOMB ||
				combo.comboType == CardComboType::ROCKET) {
				playerProfiles[player].bombUsed++;
				playerProfiles[player].aggressivePlay++;
			}
			else if (combo.comboLevel >= 10) { // J以上为大牌
				playerProfiles[player].aggressivePlay++;
			}
			else if (combo.comboLevel <= 5) { // 8以下为小牌
				playerProfiles[player].conservativePlay++;
			}

			// 推断对手牌型
			inferOpponentCards(player, combo);
		}

		playerProfiles[player].totalActions++;

		// 重新归一化概率分布
		normalizeProbabilities();
	}

	// 根据出牌推断对手剩余牌型
	static void inferOpponentCards(int player, const CardCombo& combo) {
		if (player == myPosition) return; // 不需要推断自己

		// 统计已出牌的等级
		short playedCounts[MAX_LEVEL + 1] = { 0 };
		for (Card c : combo.cards) {
			playedCounts[card2level(c)]++;
		}

		// === 关键推断逻辑 ===

		// 1. 如果出了单张，说明该等级至少有1张
		if (combo.comboType == CardComboType::SINGLE) {
			Level level = combo.comboLevel;
			// 检查是否还有同等级的牌未出
			for (Card c = level * 4; c < (level + 1) * 4 && c < 54; c++) {
				if (cardOwner[c] == -1) {
					// 如果出了单张，大概率没有对子/三条
					// 降低该玩家持有同等级其他牌的概率
					cardProbability[player][c] *= 0.3;
				}
			}
		}

		// 2. 如果出了对子，说明至少有2张，可能没有3张或4张
		else if (combo.comboType == CardComboType::PAIR) {
			Level level = combo.comboLevel;
			for (Card c = level * 4; c < (level + 1) * 4 && c < 54; c++) {
				if (cardOwner[c] == -1) {
					// 出了对子，可能还有第3张，概率适中
					cardProbability[player][c] *= 0.5;
				}
			}
		}

		// 3. 如果出了三条，说明没有第4张（否则会出炸弹）
		else if (combo.comboType == CardComboType::TRIPLET ||
			combo.comboType == CardComboType::TRIPLET1 ||
			combo.comboType == CardComboType::TRIPLET2) {
			Level level = combo.comboLevel;
			for (Card c = level * 4; c < (level + 1) * 4 && c < 54; c++) {
				if (cardOwner[c] == -1) {
					// 出了三条，几乎肯定没有第4张
					cardProbability[player][c] *= 0.05;
				}
			}
		}

		// 4. 如果出了顺子，分析每个等级的张数
		else if (combo.comboType == CardComboType::STRAIGHT) {
			for (Level l = 0; l <= MAX_LEVEL; l++) {
				if (playedCounts[l] == 1) {
					// 顺子中每个等级只出了1张，大概率没有对子
					for (Card c = l * 4; c < (l + 1) * 4 && c < 54; c++) {
						if (cardOwner[c] == -1) {
							cardProbability[player][c] *= 0.4;
						}
					}
				}
			}
		}

		// 5. 如果出了连对，分析每个等级的张数
		else if (combo.comboType == CardComboType::STRAIGHT2) {
			for (Level l = 0; l <= MAX_LEVEL; l++) {
				if (playedCounts[l] == 2) {
					// 连对中每个等级出了2张，可能还有第3张
					for (Card c = l * 4; c < (l + 1) * 4 && c < 54; c++) {
						if (cardOwner[c] == -1) {
							cardProbability[player][c] *= 0.6;
						}
					}
				}
			}
		}

		// 6. 如果过牌，可能手牌弱或在保留实力
		// 这个信息比较模糊，暂不做推断
	}

	// 归一化概率分布（确保未知牌的概率和为1）
	static void normalizeProbabilities() {
		// 对每张未知牌，归一化其在各玩家之间的概率分布
		for (Card c = 0; c < 54; c++) {
			if (cardOwner[c] == -1) {
				double sum = 0.0;
				for (int p = 0; p < PLAYER_COUNT; p++) {
					sum += cardProbability[p][c];
				}

				if (sum > 0.001) {
					for (int p = 0; p < PLAYER_COUNT; p++) {
						cardProbability[p][c] /= sum;
					}
				}
				else {
					// 如果概率和为0，重新初始化为均匀分布
					for (int p = 0; p < PLAYER_COUNT; p++) {
						if (p == myPosition) {
							cardProbability[p][c] = 0.0;
						}
						else {
							cardProbability[p][c] = 1.0 / (PLAYER_COUNT - 1);
						}
					}
				}
			}
		}

		// 根据剩余牌数调整概率
		adjustByRemainingCards();
	}

	// 根据剩余牌数调整概率分布
	static void adjustByRemainingCards() {
		// 统计每个玩家的已知牌数和剩余牌数
		int knownCards[PLAYER_COUNT] = { 0 };

		for (Card c = 0; c < 54; c++) {
			for (int p = 0; p < PLAYER_COUNT; p++) {
				if (cardProbability[p][c] > 0.99) {
					knownCards[p]++;
				}
			}
		}

		// 调整未知牌的概率，使其符合剩余牌数约束
		for (int p = 0; p < PLAYER_COUNT; p++) {
			int unknownCardsForPlayer = cardRemaining[p] - knownCards[p];
			if (unknownCardsForPlayer < 0) unknownCardsForPlayer = 0;

			// 计算该玩家对所有未知牌的概率和
			double totalProb = 0.0;
			for (Card c = 0; c < 54; c++) {
				if (cardOwner[c] == -1) {
					totalProb += cardProbability[p][c];
				}
			}

			// 调整系数，使概率和接近实际剩余牌数
			if (totalProb > 0.001) {
				double adjustFactor = unknownCardsForPlayer / totalProb;
				// 限制调整幅度，避免过度修正
				adjustFactor = std::max(0.1, std::min(adjustFactor, 10.0));

				for (Card c = 0; c < 54; c++) {
					if (cardOwner[c] == -1) {
						cardProbability[p][c] *= adjustFactor;
					}
				}
			}
		}
	}

	// 获取某玩家持有某张牌的概率
	static double getCardProbability(int player, Card card) {
		return cardProbability[player][card];
	}

	// 获取某玩家的行为特征
	static const PlayerProfile& getPlayerProfile(int player) {
		return playerProfiles[player];
	}

	// 估计某玩家某等级的牌数
	static double estimateCardCount(int player, Level level) {
		double expectedCount = 0.0;
		for (Card c = level * 4; c < (level + 1) * 4 && c < 54; c++) {
			if (c < 52) { // 普通牌
				expectedCount += cardProbability[player][c];
			}
			else if (c == 52 && level == level_joker) { // 小王
				expectedCount += cardProbability[player][c];
			}
			else if (c == 53 && level == level_JOKER) { // 大王
				expectedCount += cardProbability[player][c];
			}
		}
		return expectedCount;
	}

	// 评估某玩家有炸弹的概率
	static double estimateBombProbability(int player) {
		double maxProb = 0.0;
		for (Level l = 0; l < level_joker; l++) {
			double prob = 1.0;
			for (Card c = l * 4; c < (l + 1) * 4; c++) {
				prob *= cardProbability[player][c];
			}
			maxProb = std::max(maxProb, prob);
		}
		// 火箭概率
		double rocketProb = cardProbability[player][card_joker] *
			cardProbability[player][card_JOKER];
		return std::max(maxProb, rocketProb);
	}

	// 调试输出：打印概率分布（仅本地调试）
	static void debugPrint() {
#ifndef _BOTZONE_ONLINE
		std::cout << "\n=== 记牌器状态 ===\n";
		for (int p = 0; p < PLAYER_COUNT; p++) {
			if (p == myPosition) continue;
			std::cout << "玩家" << p << " ("
				<< playerProfiles[p].getPlayerType() << "):";
			std::cout << " 激进度=" << playerProfiles[p].getAggressiveness();
			std::cout << " 炸弹概率=" << estimateBombProbability(p);
			std::cout << "\n";
		}
#endif
	}
};

namespace BotzoneIO
{
	using namespace std;
	void read()
	{
		// 读入输入（平台上的输入是单行）
		string line;
		getline(cin, line);
		Json::Value input;
		Json::Reader reader;
		reader.parse(line, input);

		// 首先处理第一回合，得知自己是谁、有哪些牌
		{
			auto firstRequest = input["requests"][0u]; // 下标需要是 unsigned，可以通过在数字后面加u来做到
			auto own = firstRequest["own"];
			for (unsigned i = 0; i < own.size(); i++)
				myCards.insert(own[i].asInt());
			if (!firstRequest["bid"].isNull())
			{
				// 如果还可以叫分，则记录叫分
				auto bidHistory = firstRequest["bid"];
				myPosition = bidHistory.size();
				for (unsigned i = 0; i < bidHistory.size(); i++)
					bidInput.push_back(bidHistory[i].asInt());
			}

			// 初始化记牌器
			CardTracker::initialize();
			CardTracker::markMyCards(myCards);
		}

		// history里第一项（上上家）和第二项（上家）分别是谁的决策
		int whoInHistory[] = { (myPosition - 2 + PLAYER_COUNT) % PLAYER_COUNT, (myPosition - 1 + PLAYER_COUNT) % PLAYER_COUNT };

		int turn = input["requests"].size();
		for (int i = 0; i < turn; i++)
		{
			auto request = input["requests"][i];
			auto llpublic = request["publiccard"];
			if (!llpublic.isNull())
			{
				// 第一次得知公共牌、地主叫分和地主是谁
				landlordPosition = request["landlord"].asInt();
				landlordBid = request["finalbid"].asInt();
				myPosition = request["pos"].asInt();
				whoInHistory[0] = (myPosition - 2 + PLAYER_COUNT) % PLAYER_COUNT;
				whoInHistory[1] = (myPosition - 1 + PLAYER_COUNT) % PLAYER_COUNT;
				cardRemaining[landlordPosition] += llpublic.size();
				for (unsigned i = 0; i < llpublic.size(); i++)
				{
					landlordPublicCards.insert(llpublic[i].asInt());
					if (landlordPosition == myPosition)
						myCards.insert(llpublic[i].asInt());
				}

				// 更新记牌器：标记地主公开牌
				CardTracker::markLandlordPublicCards(landlordPublicCards);
			}

			auto history = request["history"]; // 每个历史中有上家和上上家出的牌
			if (history.isNull())
				continue;
			stage = Stage::PLAYING;

			// 逐次恢复局面到当前
			int howManyPass = 0;
			for (int p = 0; p < 2; p++)
			{
				int player = whoInHistory[p];	// 是谁出的牌
				auto playerAction = history[p]; // 出的哪些牌
				vector<Card> playedCards;
				for (unsigned _ = 0; _ < playerAction.size(); _++) // 循环枚举这个人出的所有牌
				{
					int card = playerAction[_].asInt(); // 这里是出的一张牌
					playedCards.push_back(card);
				}
				whatTheyPlayed[player].push_back(playedCards); // 记录这段历史
				cardRemaining[player] -= playerAction.size();

				if (playerAction.size() == 0)
					howManyPass++;
				else
					lastValidCombo = CardCombo(playedCards.begin(), playedCards.end());

				// 更新记牌器
				CardTracker::updatePlayedCards(player, playedCards);
			}

			if (howManyPass == 2)
				lastValidCombo = CardCombo();

			if (i < turn - 1)
			{
				// 还要恢复自己曾经出过的牌
				auto playerAction = input["responses"][i]; // 出的哪些牌
				vector<Card> playedCards;
				for (unsigned _ = 0; _ < playerAction.size(); _++) // 循环枚举自己出的所有牌
				{
					int card = playerAction[_].asInt(); // 这里是自己出的一张牌
					myCards.erase(card);				// 从自己手牌中删掉
					playedCards.push_back(card);
				}
				whatTheyPlayed[myPosition].push_back(playedCards); // 记录这段历史
				cardRemaining[myPosition] -= playerAction.size();

				// 更新记牌器（自己的出牌）
				CardTracker::updatePlayedCards(myPosition, playedCards);
			}
		}
	}

	/**
	* 输出叫分（0, 1, 2, 3 四种之一）
	*/
	void bid(int value)
	{
		Json::Value result;
		result["response"] = value;

		Json::FastWriter writer;
		cout << writer.write(result) << endl;
	}

	/**
	* 输出打牌决策，begin是迭代器起点，end是迭代器终点
	* CARD_ITERATOR是Card（即short）类型的迭代器
	*/
	template <typename CARD_ITERATOR>
	void play(CARD_ITERATOR begin, CARD_ITERATOR end)
	{
		Json::Value result, response(Json::arrayValue);
		for (; begin != end; begin++)
			response.append(*begin);
		result["response"] = response;

		Json::FastWriter writer;
		cout << writer.write(result) << endl;
	}
}
/////////////////////////////////////////////////////////////上
// 在main函数前添加手牌评估函数
int evaluateHandStrength(const set<Card>& hand) {
	int score = 0;
	short counts[MAX_LEVEL + 1] = {};

	// 统计每种等级的牌数量
	for (Card c : hand) {
		Level level = card2level(c);
		counts[level]++;
	}

	// 特殊牌型加分
	// 王炸
	if (counts[level_joker] > 0 && counts[level_JOKER] > 0) {
		score += 20;
	}

	// 炸弹
	for (Level l = 0; l <= MAX_LEVEL; l++) {
		if (counts[l] == 4) {
			score += 15; // 炸弹基础分
			// 高级炸弹额外加分
			if (l >= 10) score += 5; // J以上的炸弹
			if (l >= 12) score += 5; // 2以上的炸弹
		}
	}

	// 三条
	for (Level l = 0; l <= MAX_LEVEL; l++) {
		if (counts[l] == 3) {
			score += 8;
			if (l >= 10) score += 2;
		}
	}

	// 对子
	for (Level l = 0; l <= MAX_LEVEL; l++) {
		if (counts[l] == 2) {
			score += 4;
			if (l >= 10) score += 1;
		}
	}

	// 大牌单张
	if (counts[level_JOKER] > 0) score += 8;      // 大王
	if (counts[level_joker] > 0) score += 6;      // 小王
	if (counts[12] > 0) score += 4;               // 2
	if (counts[11] > 0) score += 3;               // A
	if (counts[10] > 0) score += 2;               // K
	if (counts[9] > 0) score += 1;                // Q

	// 检查顺子潜力
	int straightLength = 0;
	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
		if (counts[l] >= 1) {
			straightLength++;
			if (straightLength >= 5) {
				score += straightLength - 4; // 每多一张加1分
			}
		}
		else {
			straightLength = 0;
		}
	}

	// 检查连对潜力
	int pairStraightLength = 0;
	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
		if (counts[l] >= 2) {
			pairStraightLength++;
			if (pairStraightLength >= 3) {
				score += (pairStraightLength - 2) * 2;
			}
		}
		else {
			pairStraightLength = 0;
		}
	}

	return score;
}


// MCTS节点类
class MCTSNode {
public:
	CardCombo move;                    // 该节点代表的出牌动作
	MCTSNode* parent;                  // 父节点
	vector<MCTSNode*> children;        // 子节点
	int visits;                        // 访问次数
	double totalScore;                 // 总分数
	bool fullyExpanded;                // 是否完全展开

	MCTSNode(const CardCombo& m, MCTSNode* p = nullptr)
		: move(m), parent(p), visits(0), totalScore(0.0), fullyExpanded(false) {}

	~MCTSNode() {
		for (MCTSNode* child : children) {
			delete child;
		}
	}

	// UCB1公式计算节点价值
	double getUCB1(double explorationParam = 1.414) const {
		if (visits == 0) return 1e9; // 未访问的节点优先级最高
		if (!parent) return totalScore / visits;

		double exploitation = totalScore / visits;
		double exploration = explorationParam * sqrt(log(parent->visits) / visits);
		return exploitation + exploration;
	}
};

// 游戏状态类（用于MCTS模拟）
struct GameState {
	vector<set<Card>> playerCards;     // 每个玩家的手牌
	short cardRemaining[PLAYER_COUNT]; // 每个玩家剩余牌数
	int currentPlayer;                 // 当前出牌玩家
	int landlordPosition;              // 地主位置
	CardCombo lastValidCombo;          // 上一个有效出牌组合
	int passCount;                     // 连续过牌次数

	GameState() : currentPlayer(0), landlordPosition(0), passCount(0) {
		playerCards.resize(PLAYER_COUNT);
		memset(cardRemaining, 0, sizeof(cardRemaining));
	}

	// 检查游戏是否结束
	bool isTerminal() const {
		for (int i = 0; i < PLAYER_COUNT; i++) {
			if (cardRemaining[i] == 0) return true;
		}
		return false;
	}

	// 获取当前玩家的胜者（0=地主赢，1=农民赢，-1=未结束）
	int getWinner() const {
		if (cardRemaining[landlordPosition] == 0) return 0; // 地主赢
		for (int i = 0; i < PLAYER_COUNT; i++) {
			if (i != landlordPosition && cardRemaining[i] == 0) {
				return 1; // 农民赢
			}
		}
		return -1; // 游戏未结束
	}
};

// 智能出牌策略类
class SmartPlayStrategy {
private:
	set<Card> myCards;
	int myPosition;
	int landlordPosition;
	short cardRemaining[PLAYER_COUNT];
	CardCombo lastValidCombo;

	// MCTS参数
	static const int MCTS_ITERATIONS = 200;      // 增加模拟次数（从100增加到200）
	static const int SIMULATION_DEPTH = 50;      // 增加模拟深度（从30增加到50）
	static constexpr double EXPLORATION_PARAM = 1.414; // UCB1探索参数

public:
	SmartPlayStrategy(const set<Card>& cards, int pos, int landlordPos,
		const short remaining[], const CardCombo& lastCombo)
		: myCards(cards), myPosition(pos), landlordPosition(landlordPos),
		lastValidCombo(lastCombo) {
		memcpy(cardRemaining, remaining, sizeof(cardRemaining));
	}

	// 主要决策函数 - 使用MCTS增强的分层决策机制
	CardCombo makeDecision() {
		HandAnalysis analysis = analyzeHand();

		// 【记牌器调试信息】
		CardTracker::debugPrint();

		// 判断条件：1.我是地主  2.我还没有出过牌
		if (myPosition == landlordPosition && whatTheyPlayed[myPosition].empty()) {
			// 地主第一轮，必须出牌
			return activePlay();
		}

		// 保底条件：如果是我主动出牌（上家和上上家都过牌），直接出牌
		if (lastValidCombo.comboType == CardComboType::PASS) {
			// 主动出牌阶段，必须出牌
			return activePlay();
		}

		// 第1层：快速结束判断
		CardCombo quickWin = checkQuickWin(analysis);
		if (quickWin.comboType != CardComboType::INVALID &&
			quickWin.comboType != CardComboType::PASS) {
			return quickWin;
		}

		// 第2层：使用MCTS进行跟牌决策（结合记牌器信息）
		return followPlayWithMCTS();
	}

private:
	// 手牌分析结构
	struct HandAnalysis {
		short counts[MAX_LEVEL + 1] = { 0 };
		vector<int> singleCards;      // 单张
		vector<int> pairs;           // 对子
		vector<int> triples;         // 三条
		vector<int> bombs;           // 炸弹
		int totalScore = 0;
		bool hasRocket = false;
		int maxChainLength = 0;
	};
	private:
    // 核心：计算跑完这手牌最少需要几手 (贪心算法简化版)
		int calculateMinTurns(short counts[]) const {
			int turns = 0;
			short temp[MAX_LEVEL + 1];
			memcpy(temp, counts, sizeof(temp));

			// 1. 抽离王炸
			if (temp[level_joker] && temp[level_JOKER]) {
				turns++;
				temp[level_joker] = 0;
				temp[level_JOKER] = 0;
			}

			// 2. 抽离炸弹
			for (int l = 0; l <= MAX_LEVEL; l++) {
				if (temp[l] == 4) { turns++; temp[l] = 0; }
			}

			// 3. 抽离顺子 (从长到短扫描)
			for (int len = 12; len >= 5; len--) {
				for (int start = 0; start <= MAX_STRAIGHT_LEVEL - len + 1; start++) {
					bool canForm = true;
					for (int i = 0; i < len; i++) if (temp[start + i] == 0) { canForm = false; break; }
					if (canForm) {
						turns++;
						for (int i = 0; i < len; i++) temp[start + i]--;
						start--; // 尝试在同一位置再次匹配
					}
				}
			}

			// 4. 抽离连对
			for (int len = 10; len >= 3; len--) {
				for (int start = 0; start <= MAX_STRAIGHT_LEVEL - len + 1; start++) {
					bool canForm = true;
					for (int i = 0; i < len; i++) if (temp[start + i] < 2) { canForm = false; break; }
					if (canForm) {
						turns++;
						for (int i = 0; i < len; i++) temp[start + i] -= 2;
						start--;
					}
				}
			}

			// 5. 抽离三条/飞机 (不带翼)
			for (int l = 0; l <= MAX_LEVEL; l++) {
				if (temp[l] >= 3) { turns++; temp[l] -= 3; }
			}

			// 6. 剩下的对子和单张
			for (int l = 0; l <= MAX_LEVEL; l++) {
				if (temp[l] == 2) { turns++; temp[l] = 0; }
				else if (temp[l] == 1) { turns++; temp[l] = 0; }
			}

			return turns;
		}

	// 分析手牌
	HandAnalysis analyzeHand() {
		HandAnalysis analysis;

		// 统计牌型
		for (Card c : myCards) {
			Level level = card2level(c);
			analysis.counts[level]++;
		}

		// 检查火箭
		if (analysis.counts[level_joker] > 0 && analysis.counts[level_JOKER] > 0) {
			analysis.hasRocket = true;
			analysis.totalScore += 20;
		}

		// 分析各种牌型
		for (Level l = 0; l <= MAX_LEVEL; l++) {
			int count = analysis.counts[l];
			if (count == 1) {
				analysis.singleCards.push_back(l);
				analysis.totalScore += getCardValue(l);
			}
			else if (count == 2) {
				analysis.pairs.push_back(l);
				analysis.totalScore += getCardValue(l) * 2 + 2;
			}
			else if (count == 3) {
				analysis.triples.push_back(l);
				analysis.totalScore += getCardValue(l) * 3 + 5;
			}
			else if (count == 4) {
				analysis.bombs.push_back(l);
				analysis.totalScore += getCardValue(l) * 4 + 15;
			}
		}

		// 分析顺子潜/力
		analysis.maxChainLength = findMaxStraight(analysis);

		return analysis;
	}
	// 第1层决策：快速结束判断
	CardCombo checkQuickWin(const HandAnalysis& analysis) {
		// 如果我只剩1-2张牌，直接出完
		if (myCards.size() <= 2) {
			vector<Card> allCards(myCards.begin(), myCards.end());
			CardCombo finish(allCards.begin(), allCards.end());
			// 如果是合法牌型或者可以PASS的情况
			if (finish.comboType != CardComboType::INVALID) {
				if (lastValidCombo.comboType == CardComboType::PASS) {
					return finish;
				}
				else if (lastValidCombo.canBeBeatenBy(finish)) {
					return finish;
				}
			}
		}

		// 如果队友只剩1-2张牌且我是农民，帮队友拿牌权
		if (myPosition != landlordPosition) {
			int partnerPos = (myPosition == 1) ? 2 : 1;
			if (cardRemaining[partnerPos] <= 2 &&
				lastValidCombo.comboType != CardComboType::PASS) {
				// 判断位置关系
				int lastPlayerPos = (myPosition - 1 + PLAYER_COUNT) % PLAYER_COUNT;

				if (lastPlayerPos == partnerPos) {
					// 我是队友的下家（队友是上家），不压队友的牌，让队友走
					CardCombo notDecided;
					notDecided.comboType = CardComboType::INVALID;
					return notDecided; // 不在此层决策，继续后续逻辑
				}
				else {
					// 我是队友的上家（地主是上家），用最大的牌压过地主，帮队友拿牌权
					CardCombo bigPlay = findBiggestPlay(analysis);
					if (bigPlay.comboType != CardComboType::INVALID &&
						lastValidCombo.canBeBeatenBy(bigPlay)) {
						return bigPlay;
					}
				}
			}
		}

		// 不在此层决策，返回INVALID标记
		CardCombo notDecided;
		notDecided.comboType = CardComboType::INVALID;
		return notDecided;
	}

	// 找最大的牌型（用于帮队友拿牌权）
	CardCombo findBiggestPlay(const HandAnalysis& analysis) {
		// 优先使用炸弹
		if (!analysis.bombs.empty()) {
			Level maxBomb = *std::max_element(analysis.bombs.begin(), analysis.bombs.end());
			vector<Card> bombCards;
			for (Card c : myCards) {
				if (card2level(c) == maxBomb) {
					bombCards.push_back(c);
					if (bombCards.size() == 4) break;
				}
			}
			if (bombCards.size() == 4) {
				return CardCombo(bombCards.begin(), bombCards.end());
			}
		}

		// 火箭
		if (analysis.hasRocket) {
			Card rocket[] = { card_joker, card_JOKER };
			return CardCombo(rocket, rocket + 2);
		}

		// 否则找能打过当前牌的最大同类型牌
		if (lastValidCombo.comboType != CardComboType::PASS) {
			return lastValidCombo.findFirstValid(myCards.begin(), myCards.end());
		}

		return CardCombo();
	}

	// 选择最强的牌（用于阻击地主）
	CardCombo selectStrongestPlay(const vector<CardCombo>& validPlays,
		const HandAnalysis& analysis) {
		CardCombo strongest;
		int maxWeight = -1;

		for (const CardCombo& play : validPlays) {
			int weight = play.getWeight();
			if (weight > maxWeight) {
				maxWeight = weight;
				strongest = play;
			}
		}

		return strongest;
	}



	// 单张牌价值
	int getCardValue(Level level) {
		if (level == level_JOKER) return 8;
		if (level == level_joker) return 6;
		if (level == 12) return 4; // 2
		if (level == 11) return 3; // A
		if (level >= 8) return 2;  // J, Q, K
		return 1;                  // 3-10
	}

	// 寻找最长顺子
	int findMaxStraight(const HandAnalysis& analysis) {
		int maxLen = 0;
		int currentLen = 0;

		for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
			if (analysis.counts[l] >= 1) {
				currentLen++;
				maxLen = std::max(maxLen, currentLen);
			}
			else {
				currentLen = 0;
			}
		}
		return maxLen;
	}

	// 主动出牌策略
	CardCombo activePlay() {
		// 分析手牌结构
		HandAnalysis analysis = analyzeHand();

		// 【修改】取消激进策略，统一使用MCTS智能决策
		// 不再根据totalScore做特殊判断，让MCTS自己评估最优出牌

		// 农民策略：如果队友牌很少，尽量出大牌帮队友走
		if (myPosition != landlordPosition) {
			int partnerPos = (myPosition == 1) ? 2 : 1;
			if (cardRemaining[partnerPos] <= 3) {
				CardCombo helperPlay = findHelperPlay(analysis);
				if (helperPlay.comboType != CardComboType::INVALID &&
					helperPlay.comboType != CardComboType::PASS) {
					return helperPlay;
				}
			}
		}

		// === MCTS智能决策（主动出牌阶段） ===

		// 生成所有可能的主动出牌选项
		vector<CardCombo> activePlayOptions = generateActivePlayOptions(analysis);

		// 如果有多个选项，使用MCTS选择最优出牌
		if (activePlayOptions.size() > 1) {
			CardCombo mctsChoice = runMCTS(activePlayOptions);
			if (mctsChoice.comboType != CardComboType::INVALID &&
				mctsChoice.comboType != CardComboType::PASS) {
				return mctsChoice;
			}
		}

		// 如果只有一个选项，直接返回
		if (!activePlayOptions.empty()) {
			return activePlayOptions[0];
		}

		// === Fallback：传统最小牌策略 ===

		CardCombo minimalPlay = findMinimalPlay(analysis);
		if (minimalPlay.comboType != CardComboType::INVALID &&
			minimalPlay.comboType != CardComboType::PASS) {
			return minimalPlay;
		}

		// 最保守策略：出第一张牌
		if (!myCards.empty()) {
			Card firstCard = *myCards.begin();
			return CardCombo(&firstCard, &firstCard + 1);
		}

		// 理论上不会执行到这里
		return CardCombo();
	}


	vector<CardCombo> generateActivePlayOptions(const HandAnalysis& analysis) {
		vector<CardCombo> options;
		set<string> uniqueCheck;

		auto addOption = [&](const CardCombo& combo) {
			if (combo.comboType == CardComboType::INVALID) return;
			string key = "";
			for (Card c : combo.cards) key += std::to_string(c) + ",";
			if (uniqueCheck.find(key) == uniqueCheck.end()) {
				uniqueCheck.insert(key);
				options.push_back(combo);
			}
		};

		// 1. 基础牌型：只选最小的（跑牌）和最大的（抢权）
		// 散牌：不拆炸弹
		if (!analysis.singleCards.empty()) {
			Level minS = analysis.singleCards.front();
			Level maxS = analysis.singleCards.back();
			for (Card c : myCards) if (card2level(c) == minS) { addOption(CardCombo(&c, &c + 1)); break; }
			for (Card c : myCards) if (card2level(c) == maxS) { addOption(CardCombo(&c, &c + 1)); break; }
		}

		// 对子：只选最小的
		if (!analysis.pairs.empty()) {
			Level minP = analysis.pairs.front();
			vector<Card> pCards;
			for (Card c : myCards) if (card2level(c) == minP) { pCards.push_back(c); if (pCards.size() == 2) break; }
			addOption(CardCombo(pCards.begin(), pCards.end()));
		}

		// 2. 组合牌型：优先考虑消耗牌数最多的组合（顺子、飞机、连对）
		// 这里的策略是：长组合在主动出牌时通常是优解
		vector<CardCombo> straights = generateAllStraightOptions(analysis);
		if (!straights.empty()) addOption(straights.back()); // 添加最长的

		vector<CardCombo> pairStraights = generateAllPairStraightOptions(analysis);
		if (!pairStraights.empty()) addOption(pairStraights.back());

		// 3. 三带一/二：尝试最小的三条搭配最小的带牌
		if (!analysis.triples.empty()) {
			Level minT = analysis.triples.front();
			// 尝试三带一
			if (!analysis.singleCards.empty()) {
				vector<Card> t1 = findTripleWithSingle(minT, analysis.singleCards.front());
				if (!t1.empty()) addOption(CardCombo(t1.begin(), t1.end()));
			}
			// 尝试三带二
			if (!analysis.pairs.empty()) {
				vector<Card> t2 = findTripleWithPair(minT, analysis.pairs.front());
				if (!t2.empty()) addOption(CardCombo(t2.begin(), t2.end()));
			}
		}

		// 4. 特殊：如果地主只剩 1-2 张牌，增加炸弹作为主动出牌选项以防万一
		int opponentMin = 20;
		for(int i=0; i<PLAYER_COUNT; i++) if(i != myPosition) opponentMin = std::min(opponentMin, (int)cardRemaining[i]);
		
		if (opponentMin <= 2 && !analysis.bombs.empty()) {
			Level bL = analysis.bombs.front();
			vector<Card> bCards;
			for (Card c : myCards) if (card2level(c) == bL) bCards.push_back(c);
			addOption(CardCombo(bCards.begin(), bCards.end()));
		}

		// 5. 保底：如果选项太少，加入最小的一张牌
		if (options.empty() && !myCards.empty()) {
			Card c = *myCards.begin();
			addOption(CardCombo(&c, &c + 1));
		}

		return options;
	}
	// 生成主动出牌的所有可能选项（为MCTS准备）
	// 【增强版】：生成更多样化的组合，解决大局观问题
	// 【关键优化】：禁止拆炸弹
	// vector<CardCombo> generateActivePlayOptions(const HandAnalysis& analysis) {
	// 	vector<CardCombo> options;

	// 	// === 1. 单张选项 ===
	// 	// 添加最小、中等、最大的单牌（提供更多选择）
	// 	// 【优化】过滤掉炸弹中的牌
	// 	int singleCount = 0;
	// 	for (int idx = 0; idx < (int)analysis.singleCards.size() && singleCount < 4; idx++) {
	// 		Level single = analysis.singleCards[idx];

	// 		// 【关键检查】跳过炸弹中的牌
	// 		if (std::find(analysis.bombs.begin(), analysis.bombs.end(), single) != analysis.bombs.end()) {
	// 			continue;  // 跳过炸弹，不拆！
	// 		}

	// 		// 选择最小的2张、中间的1张、最大的1张
	// 		if (idx < 2 || idx == (int)analysis.singleCards.size() / 2 || idx == (int)analysis.singleCards.size() - 1) {
	// 			for (Card c : myCards) {
	// 				if (card2level(c) == single) {
	// 					options.push_back(CardCombo(&c, &c + 1));
	// 					singleCount++;
	// 					break;
	// 				}
	// 			}
	// 		}
	// 	}

	// 	// === 2. 对子选项 ===
	// 	// 添加最小的几个对子
	// 	// 【优化】过滤掉炸弹中的对子
	// 	int pairCount = 0;
	// 	for (Level pair : analysis.pairs) {
	// 		if (pairCount >= 3) break; // 增加到3个对子选项

	// 		// 【关键检查】跳过炸弹中的牌
	// 		if (std::find(analysis.bombs.begin(), analysis.bombs.end(), pair) != analysis.bombs.end()) {
	// 			continue;  // 跳过炸弹，不拆！
	// 		}

	// 		vector<Card> pairCards;
	// 		for (Card c : myCards) {
	// 			if (card2level(c) == pair && pairCards.size() < 2) {
	// 				pairCards.push_back(c);
	// 			}
	// 		}
	// 		if (pairCards.size() == 2) {
	// 			options.push_back(CardCombo(pairCards.begin(), pairCards.end()));
	// 			pairCount++;
	// 		}
	// 	}

	// 	// === 3. 三张选项 ===
	// 	// 添加最小的几个三张
	// 	// 【优化】过滤掉炸弹中的三张
	// 	int tripleOnlyCount = 0;
	// 	for (Level triple : analysis.triples) {
	// 		if (tripleOnlyCount >= 2) break;

	// 		// 【关键检查】跳过炸弹中的牌
	// 		if (std::find(analysis.bombs.begin(), analysis.bombs.end(), triple) != analysis.bombs.end()) {
	// 			continue;  // 跳过炸弹，不拆！
	// 		}

	// 		vector<Card> tripleCards;
	// 		for (Card c : myCards) {
	// 			if (card2level(c) == triple && tripleCards.size() < 3) {
	// 				tripleCards.push_back(c);
	// 			}
	// 		}
	// 		if (tripleCards.size() == 3) {
	// 			options.push_back(CardCombo(tripleCards.begin(), tripleCards.end()));
	// 			tripleOnlyCount++;
	// 		}
	// 	}

	// 	// === 4. 三带一选项（多样化组合） ===
	// 	// 尝试每个三条搭配不同的单张
	// 	// 【优化】三条和单张都不能是炸弹
	// 	for (Level triple : analysis.triples) {
	// 		// 跳过炸弹
	// 		if (std::find(analysis.bombs.begin(), analysis.bombs.end(), triple) != analysis.bombs.end()) {
	// 			continue;
	// 		}

	// 		int triplet1Count = 0;
	// 		for (Level single : analysis.singleCards) {
	// 			// 跳过炸弹
	// 			if (std::find(analysis.bombs.begin(), analysis.bombs.end(), single) != analysis.bombs.end()) {
	// 				continue;
	// 			}

	// 			if (single != triple && triplet1Count < 2) { // 每个三条最多生成2个三带一
	// 				vector<Card> play = findTripleWithSingle(triple, single);
	// 				if (!play.empty()) {
	// 					CardCombo combo(play.begin(), play.end());
	// 					if (combo.comboType == CardComboType::TRIPLET1) {
	// 						options.push_back(combo);
	// 						triplet1Count++;
	// 					}
	// 				}
	// 			}
	// 		}
	// 	}

	// 	// === 5. 三带二选项（多样化组合） ===
	// 	// 尝试每个三条搭配不同的对子
	// 	// 【优化】三条和对子都不能是炸弹
	// 	for (Level triple : analysis.triples) {
	// 		// 跳过炸弹
	// 		if (std::find(analysis.bombs.begin(), analysis.bombs.end(), triple) != analysis.bombs.end()) {
	// 			continue;
	// 		}

	// 		int triplet2Count = 0;
	// 		for (Level pair : analysis.pairs) {
	// 			// 跳过炸弹
	// 			if (std::find(analysis.bombs.begin(), analysis.bombs.end(), pair) != analysis.bombs.end()) {
	// 				continue;
	// 			}

	// 			if (pair != triple && triplet2Count < 2) { // 每个三条最多生成2个三带二
	// 				vector<Card> play = findTripleWithPair(triple, pair);
	// 				if (!play.empty()) {
	// 					CardCombo combo(play.begin(), play.end());
	// 					if (combo.comboType == CardComboType::TRIPLET2) {
	// 						options.push_back(combo);
	// 						triplet2Count++;
	// 					}
	// 				}
	// 			}
	// 		}
	// 	}

	// 	// === 6. 顺子选项（多样化） ===
	// 	// 生成不同长度的顺子（5、 6、7、...直到最长）
	// 	if (analysis.maxChainLength >= 5) {
	// 		// 生成不同起点和长度的顺子
	// 		vector<CardCombo> straightOptions = generateAllStraightOptions(analysis);
	// 		options.insert(options.end(), straightOptions.begin(), straightOptions.end());
	// 	}

	// 	// === 7. 连对选项（多样化） ===
	// 	// 生成不同长度的连对（3、4、5对...）
	// 	if (hasPairStraightPotential(analysis)) {
	// 		vector<CardCombo> pairStraightOptions = generateAllPairStraightOptions(analysis);
	// 		options.insert(options.end(), pairStraightOptions.begin(), pairStraightOptions.end());
	// 	}

	// 	// === 8. 飞机选项（如果有连续三条） ===
	// 	if (hasPlanePatential(analysis)) {
	// 		vector<CardCombo> planeOptions = generateAllPlaneOptions(analysis);
	// 		options.insert(options.end(), planeOptions.begin(), planeOptions.end());
	// 	}

	// 	// === 9. 四带二选项（如果有四条） ===
	// 	if (!analysis.bombs.empty()) {
	// 		vector<CardCombo> quadOptions = generateQuadrupleOptions(analysis);
	// 		options.insert(options.end(), quadOptions.begin(), quadOptions.end());
	// 	}

	// 	// === 10. 过滤无效选项并去重 ===
	// 	vector<CardCombo> validOptions;
	// 	set<string> uniqueCheck; // 用于去重

	// 	for (const CardCombo& option : options) {
	// 		if (option.comboType != CardComboType::INVALID &&
	// 			option.comboType != CardComboType::PASS) {
	// 			// 生成唯一标识（基于牌的内容）
	// 			string key = "";
	// 			for (Card c : option.cards) {
	// 				key += std::to_string(c) + ",";
	// 			}

	// 			if (uniqueCheck.find(key) == uniqueCheck.end()) {
	// 				uniqueCheck.insert(key);
	// 				validOptions.push_back(option);
	// 			}
	// 		}
	// 	}

	// 	return validOptions;
	// }

	// 生成所有可能的顺子组合（不同起点、不同长度）
	// 【增强版】：防止拆散其他牌型
	vector<CardCombo> generateAllStraightOptions(const HandAnalysis& analysis) {
		vector<CardCombo> straightOptions;

		// 遍历所有可能的起始位置
		for (Level start = 0; start <= MAX_STRAIGHT_LEVEL - 4; start++) {
			// 检查从 start 开始有多长的连续
			int maxLen = 0;
			for (Level l = start; l <= MAX_STRAIGHT_LEVEL; l++) {
				if (analysis.counts[l] >= 1) {
					maxLen++;
				}
				else {
					break;
				}
			}

			// 如果连续长度 >= 5，生成不同长度的顺子
			if (maxLen >= 5) {
				// 生成 5张、6张、...、maxLen张的顺子
				for (int len = 5; len <= maxLen && len <= 12; len++) {
					vector<Card> straight;

					// 【关键优化】检查是否会拆散牌型
					bool willBreakPattern = false;
					int pairsUsed = 0;      // 会拆散多少个对子
					int triplesUsed = 0;    // 会拆散多少个三条
					int bombsUsed = 0;      // 会拆散多少个炸弹

					// 预判断会拆散哪些牌型
					for (Level l = start; l < start + len; l++) {
						if (analysis.counts[l] == 4) {
							bombsUsed++;  // 拆炸弹！
							willBreakPattern = true;
						}
						else if (analysis.counts[l] == 3) {
							triplesUsed++; // 拆三条
						}
						else if (analysis.counts[l] == 2) {
							pairsUsed++;   // 拆对子
						}
					}

					// 【过滤规则】
					// 1. 绝对不拆炸弹
					if (bombsUsed > 0) {
						continue; // 跳过这个顺子
					}

					// 2. 不拆超过2个三条（可能是飞机）
					if (triplesUsed >= 2) {
						continue; // 跳过，保留飞机潜力
					}

					// 3. 不拆超过3个对子（可能是连对）
					if (pairsUsed >= 3) {
						// 检查这些对子是否连续
						bool isPairStraight = true;
						for (Level l = start; l < start + len - 1; l++) {
							if (analysis.counts[l] >= 2 && analysis.counts[l + 1] >= 2) {
								continue;
							}
							else if (analysis.counts[l] < 2 || analysis.counts[l + 1] < 2) {
								isPairStraight = false;
								break;
							}
						}

						if (isPairStraight) {
							continue; // 跳过，保留连对潜力
						}
					}

					// 4. 拆了1个三条时，如果还拆2个以上对子，要谨慎
					if (triplesUsed >= 1 && pairsUsed >= 2) {
						// 这个顺子拆散了太多牌型，评分会降低
						// 但不直接跳过，让MCTS决定
					}

					// 构建顺子
					for (Level l = start; l < start + len; l++) {
						// 找到该等级的一张牌
						for (Card c : myCards) {
							if (card2level(c) == l) {
								straight.push_back(c);
								break;
							}
						}
					}

					if ((int)straight.size() == len) {
						CardCombo combo(straight.begin(), straight.end());
						if (combo.comboType == CardComboType::STRAIGHT) {
							straightOptions.push_back(combo);
						}
					}
				}
			}
		}

		return straightOptions;
	}

	// 检查是否有连对潜力
	bool hasPairStraightPotential(const HandAnalysis& analysis) {
		int pairCount = 0;
		for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
			if (analysis.counts[l] >= 2) {
				pairCount++;
				if (pairCount >= 3) return true;
			}
			else {
				pairCount = 0;
			}
		}
		return false;
	}

	// 生成所有可能的连对组合
	vector<CardCombo> generateAllPairStraightOptions(const HandAnalysis& analysis) {
		vector<CardCombo> pairStraightOptions;

		// 遍历所有可能的起始位置
		for (Level start = 0; start <= MAX_STRAIGHT_LEVEL - 2; start++) {
			// 检查从 start 开始有多长的连续对子
			int maxLen = 0;
			for (Level l = start; l <= MAX_STRAIGHT_LEVEL; l++) {
				if (analysis.counts[l] >= 2) {
					maxLen++;
				}
				else {
					break;
				}
			}

			// 如果连续长度 >= 3，生成不同长度的连对
			if (maxLen >= 3) {
				// 生成 3对、4对、...、maxLen对的连对
				for (int len = 3; len <= maxLen && len <= 10; len++) {
					vector<Card> pairStraight;
					for (Level l = start; l < start + len; l++) {
						// 找到该等级的两张牌
						int foundCount = 0;
						for (Card c : myCards) {
							if (card2level(c) == l && foundCount < 2) {
								pairStraight.push_back(c);
								foundCount++;
							}
						}
					}

					if ((int)pairStraight.size() == len * 2) {
						CardCombo combo(pairStraight.begin(), pairStraight.end());
						if (combo.comboType == CardComboType::STRAIGHT2) {
							pairStraightOptions.push_back(combo);
						}
					}
				}
			}
		}

		return pairStraightOptions;
	}

	// 检查是否有飞机潜力（连续的三条）
	bool hasPlanePatential(const HandAnalysis& analysis) {
		if (analysis.triples.size() < 2) return false;

		// 检查是否有连续的三条
		for (size_t i = 0; i < analysis.triples.size() - 1; i++) {
			if (analysis.triples[i + 1] == analysis.triples[i] + 1) {
				return true;
			}
		}
		return false;
	}

	// 生成飞机选项（不带翼、带小翼、带大翼）
	vector<CardCombo> generateAllPlaneOptions(const HandAnalysis& analysis) {
		vector<CardCombo> planeOptions;

		// 寻找所有连续的三条组合
		for (Level start = 0; start <= MAX_STRAIGHT_LEVEL - 1; start++) {
			// 检查从start开始有多少连续的三条
			int maxLen = 0;
			for (Level l = start; l <= MAX_STRAIGHT_LEVEL; l++) {
				if (analysis.counts[l] >= 3) {
					maxLen++;
				}
				else {
					break;
				}
			}

			// 如果有2个及以上连续三条，生成飞机
			if (maxLen >= 2) {
				for (int len = 2; len <= maxLen && len <= 5; len++) {
					// 1. 飞机不带翼
					vector<Card> plane;
					for (Level l = start; l < start + len; l++) {
						int count = 0;
						for (Card c : myCards) {
							if (card2level(c) == l && count < 3) {
								plane.push_back(c);
								count++;
							}
						}
					}

					if ((int)plane.size() == len * 3) {
						CardCombo combo(plane.begin(), plane.end());
						if (combo.comboType == CardComboType::PLANE) {
							planeOptions.push_back(combo);
						}
					}
				}
			}
		}

		return planeOptions;
	}

	// 生成四带二选项
	vector<CardCombo> generateQuadrupleOptions(const HandAnalysis& analysis) {
		vector<CardCombo> quadOptions;

		for (Level bomb : analysis.bombs) {
			// 收集四条
			vector<Card> quadCards;
			for (Card c : myCards) {
				if (card2level(c) == bomb) {
					quadCards.push_back(c);
				}
			}

			if (quadCards.size() != 4) continue;

			// 1. 四带两只（带两张单牌）
			if (analysis.singleCards.size() >= 2) {
				vector<Card> finalQuad = quadCards;
				int added = 0;

				for (Level single : analysis.singleCards) {
					if (single != bomb && added < 2) {
						for (Card c : myCards) {
							if (card2level(c) == single &&
								std::find(finalQuad.begin(), finalQuad.end(), c) == finalQuad.end()) {
								finalQuad.push_back(c);
								added++;
								break;
							}
						}
					}
				}

				if (finalQuad.size() == 6) {
					CardCombo combo(finalQuad.begin(), finalQuad.end());
					if (combo.comboType == CardComboType::QUADRUPLE2) {
						quadOptions.push_back(combo);
					}
				}
			}

			// 2. 四带两对
			if (analysis.pairs.size() >= 2) {
				vector<Card> quad4 = quadCards;
				int pairAdded = 0;

				for (Level pair : analysis.pairs) {
					if (pair != bomb && pairAdded < 2) {
						int count = 0;
						for (Card c : myCards) {
							if (card2level(c) == pair && count < 2 &&
								std::find(quad4.begin(), quad4.end(), c) == quad4.end()) {
								quad4.push_back(c);
								count++;
							}
						}
						if (count == 2) pairAdded++;
					}
				}

				if (quad4.size() == 8) {
					CardCombo combo(quad4.begin(), quad4.end());
					if (combo.comboType == CardComboType::QUADRUPLE4) {
						quadOptions.push_back(combo);
					}
				}
			}
		}

		return quadOptions;
	}

	// 跟牌策略（使用MCTS）
	CardCombo followPlayWithMCTS() {
		vector<CardCombo> validPlays = findAllValidPlays();

		if (validPlays.empty()) {
			return CardCombo(); // 过牌
		}

		// 如果只有一个选项，直接返回
		if (validPlays.size() == 1) {
			return validPlays[0];
		}

		// 【记牌器增强】根据对手行为特征调整策略
		int lastPlayerPos = (myPosition - 1 + PLAYER_COUNT) % PLAYER_COUNT;
		const PlayerProfile& lastPlayerProfile = CardTracker::getPlayerProfile(lastPlayerPos);

		// 如果上家是激进型玩家，且出的是大牌，考虑让牌
		if (lastPlayerProfile.getAggressiveness() > 0.7 &&
			lastValidCombo.comboLevel >= 10 &&
			lastValidCombo.comboType != CardComboType::BOMB &&
			lastValidCombo.comboType != CardComboType::ROCKET) {
			// 激进型玩家可能在诱骗，适当提高过牌概率
			// 如果我不是地主且上家是队友，不过牌
			if (myPosition != landlordPosition && lastPlayerPos != landlordPosition) {
				// 队友出的牌，不压
				return CardCombo();
			}
			// 如果是地主出的，且我是农民，评估是否要压
			if (lastPlayerPos == landlordPosition && myPosition != landlordPosition) {
				// 检查地主是否快赢了
				if (cardRemaining[landlordPosition] <= 3) {
					// 地主快赢，必须压
				}
				else if (cardRemaining[landlordPosition] >= 8) {
					// 地主牌多，可以让牌（60%概率）
					if (rand() % 100 < 60) {
						return CardCombo();
					}
				}
			}
		}

		// 【记牌器增强】检查对手炸弹概率
		if (lastValidCombo.comboType != CardComboType::BOMB &&
			lastValidCombo.comboType != CardComboType::ROCKET) {
			// 评估对手有炸弹的概率
			double opponentBombProb = 0.0;
			for (int p = 0; p < PLAYER_COUNT; p++) {
				if (p != myPosition) {
					opponentBombProb = std::max(opponentBombProb,
						CardTracker::estimateBombProbability(p));
				}
			}

			// 如果对手有炸弹的概率很高，谨慎出大牌
			if (opponentBombProb > 0.5) {
				// 过滤掉权重过高的出牌
				vector<CardCombo> filteredPlays;
				for (const CardCombo& play : validPlays) {
					if (play.getWeight() < 8) { // 只考虑权重<8的牌
						filteredPlays.push_back(play);
					}
				}

				if (!filteredPlays.empty()) {
					validPlays = filteredPlays;
				}
			}
		}

		// 使用MCTS选择最佳出牌
		CardCombo bestMove = runMCTS(validPlays);

		if (bestMove.comboType != CardComboType::INVALID) {
			return bestMove;
		}

		// Fallback：使用传统策略
		return followPlay();
	}

	// MCTS主函数（增强版）
	CardCombo runMCTS(const vector<CardCombo>& validPlays) {
		if (validPlays.empty()) return CardCombo();

		// 创建根节点
		MCTSNode* root = new MCTSNode(CardCombo());

		// 为每个合法出牌创建子节点
		for (const CardCombo& move : validPlays) {
			MCTSNode* child = new MCTSNode(move, root);
			root->children.push_back(child);
		}
		root->fullyExpanded = true;

		// 动态调整迭代次数（根据选项数量）
		int iterations = MCTS_ITERATIONS;
		if (validPlays.size() > 20) {
			iterations = MCTS_ITERATIONS * 1.5; // 选项多时增加迭代
		}
		else if (validPlays.size() < 5) {
			iterations = MCTS_ITERATIONS * 0.7; // 选项少时减少迭代
		}

		// MCTS迭代
		for (int i = 0; i < iterations; i++) {
			// 1. 选择
			MCTSNode* node = select(root);

			// 2. 模拟
			double score = simulate(node);

			// 3. 回传
			backpropagate(node, score);
		}

		// 【优化】选择胜率最高的动作（而不是访问次数最多）
		MCTSNode* bestChild = nullptr;
		double maxWinRate = -1.0;

		for (MCTSNode* child : root->children) {
			if (child->visits > 0) {
				double winRate = child->totalScore / child->visits;

				// 只考虑访问次数足够的节点（至少5次）
				if (child->visits >= 5 && winRate > maxWinRate) {
					maxWinRate = winRate;
					bestChild = child;
				}
			}
		}

		// 如果没有足够访问的节点，选择访问次数最多的
		if (!bestChild) {
			int maxVisits = -1;
			for (MCTSNode* child : root->children) {
				if (child->visits > maxVisits) {
					maxVisits = child->visits;
					bestChild = child;
				}
			}
		}

		CardCombo bestMove;
		if (bestChild) {
			bestMove = bestChild->move;
		}

		delete root; // 清理内存
		return bestMove;
	}

	// MCTS选择阶段：使用UCB1选择最有前景的节点
	MCTSNode* select(MCTSNode* node) {
		while (!node->children.empty()) {
			// 如果还有未访问的子节点，选择一个
			for (MCTSNode* child : node->children) {
				if (child->visits == 0) {
					return child;
				}
			}

			// 所有子节点都访问过，使用UCB1选择
			MCTSNode* bestChild = nullptr;
			double bestUCB = -1e9;

			for (MCTSNode* child : node->children) {
				double ucb = child->getUCB1(EXPLORATION_PARAM);
				if (ucb > bestUCB) {
					bestUCB = ucb;
					bestChild = child;
				}
			}

			node = bestChild;
		}

		return node;
	}

	// MCTS模拟阶段：模拟一局游戏到结束，返回分数（修复版）
	double simulate(MCTSNode* node) {
		// 构建初始游戏状态
		GameState state = createInitialState(node);

		// 【修复】为对手生成合理的手牌分布
		generateOpponentHandsForSimulation(state);

		// 模拟游戏进程
		int depth = 0;
		while (!state.isTerminal() && depth < SIMULATION_DEPTH) {
			// 【修复】使用智能策略模拟
			CardCombo move = simulateSmartMove(state);

			// 应用移动
			applyMove(state, move);

			// 检查是否过牌
			if (move.comboType == CardComboType::PASS) {
				state.passCount++;
				if (state.passCount >= 2) {
					// 两个玩家过牌，重置上一个有效组合
					state.lastValidCombo = CardCombo();
					state.passCount = 0;
				}
			}
			else {
				state.lastValidCombo = move;
				state.passCount = 0;
			}

			// 转到下一个玩家
			state.currentPlayer = (state.currentPlayer + 1) % PLAYER_COUNT;
			depth++;
		}

		// 评估结果
		return evaluateGameState(state);
	}

	// 回传分数
	void backpropagate(MCTSNode* node, double score) {
		while (node != nullptr) {
			node->visits++;
			node->totalScore += score;
			node = node->parent;
		}
	}

	// 创建初始游戏状态（修复版：不立即生成对手牌）
	GameState createInitialState(MCTSNode* node) {
		GameState state;
		state.landlordPosition = landlordPosition;
		state.currentPlayer = myPosition;
		state.lastValidCombo = lastValidCombo;
		state.passCount = 0;

		// 复制剩余牌数
		memcpy(state.cardRemaining, cardRemaining, sizeof(cardRemaining));

		// 【修复】初始化自己的手牌
		state.playerCards[myPosition] = myCards;

		// 对手手牌暂时为空，在simulate中生成

		// 应用节点的动作（如果有）
		if (node->move.comboType != CardComboType::INVALID &&
			node->move.comboType != CardComboType::PASS) {
			// 从自己手牌中移除这次出的牌
			for (Card c : node->move.cards) {
				state.playerCards[myPosition].erase(c);
			}
			state.cardRemaining[myPosition] -= node->move.cards.size();
			state.lastValidCombo = node->move;
			state.currentPlayer = (myPosition + 1) % PLAYER_COUNT;
		}

		return state;
	}

	// 【新增】为对手生成合理的手牌分布（信息集采样）- 优化版
	// 【记牌器增强】使用概率分布进行采样
	// void generateOpponentHandsForSimulation(GameState& state) {
	// 	// 【优化】使用vector代替set收集未知牌，减少插入删除开销
	// 	vector<Card> unknownCards;
	// 	unknownCards.reserve(54 - myCards.size());

	// 	for (Card c = 0; c < 54; c++) {
	// 		if (state.playerCards[myPosition].find(c) == state.playerCards[myPosition].end()) {
	// 			unknownCards.push_back(c);
	// 		}
	// 	}

	// 	// 【记牌器增强】按照概率分布进行加权洗牌
	// 	// 每张牌根据各玩家持有概率分配给不同玩家
	// 	vector<int> cardAssignment(unknownCards.size(), -1); // 记录每张牌分配给哪个玩家

	// 	for (size_t i = 0; i < unknownCards.size(); i++) {
	// 		Card c = unknownCards[i];

	// 		// 按照概率分布随机分配
	// 		double randVal = (double)rand() / RAND_MAX;
	// 		double cumProb = 0.0;

	// 		for (int p = 0; p < PLAYER_COUNT; p++) {
	// 			if (p == myPosition) continue; // 跳过自己

	// 			cumProb += CardTracker::getCardProbability(p, c);
	// 			if (randVal <= cumProb) {
	// 				cardAssignment[i] = p;
	// 				break;
	// 			}
	// 		}

	// 		// 如果没有分配，随机选择一个非自己的玩家
	// 		if (cardAssignment[i] == -1) {
	// 			do {
	// 				cardAssignment[i] = rand() % PLAYER_COUNT;
	// 			} while (cardAssignment[i] == myPosition);
	// 		}
	// 	}

	// 	// 将牌分配给各玩家
	// 	for (size_t i = 0; i < unknownCards.size(); i++) {
	// 		int player = cardAssignment[i];
	// 		if (player != -1 && player != myPosition) {
	// 			state.playerCards[player].insert(unknownCards[i]);
	// 		}
	// 	}

	// 	// 【修正】调整各玩家手牌数，使其符合cardRemaining
	// 	for (int p = 0; p < PLAYER_COUNT; p++) {
	// 		if (p == myPosition) continue;

	// 		int currentCount = state.playerCards[p].size();
	// 		int targetCount = state.cardRemaining[p];

	// 		// 如果牌数过多，随机移除
	// 		while (currentCount > targetCount && !state.playerCards[p].empty()) {
	// 			auto it = state.playerCards[p].begin();
	// 			std::advance(it, rand() % state.playerCards[p].size());
	// 			state.playerCards[p].erase(it);
	// 			currentCount--;
	// 		}

	// 		// 如果牌数过少，从其他玩家随机转移
	// 		while (currentCount < targetCount) {
	// 			// 找到一个牌数过多的玩家
	// 			bool found = false;
	// 			for (int otherP = 0; otherP < PLAYER_COUNT; otherP++) {
	// 				if (otherP == myPosition || otherP == p) continue;

	// 				if ((int)state.playerCards[otherP].size() > state.cardRemaining[otherP]) {
	// 					auto it = state.playerCards[otherP].begin();
	// 					Card transferCard = *it;
	// 					state.playerCards[otherP].erase(it);
	// 					state.playerCards[p].insert(transferCard);
	// 					found = true;
	// 					break;
	// 				}
	// 			}

	// 			if (!found) break; // 无法调整
	// 			currentCount++;
	// 		}
	// 	}
	// }
	void generateOpponentHandsForSimulation(GameState& state) {
		vector<Card> unknownCards;
		for (Card c = 0; c < 54; c++) {
			// 排除掉我已经知道位置的牌
			if (state.playerCards[myPosition].find(c) == state.playerCards[myPosition].end() && cardOwner[c] == -1) {
				unknownCards.push_back(c);
			}
		}

		// 随机洗牌增强多样性
		std::random_shuffle(unknownCards.begin(), unknownCards.end());

		for (Card c : unknownCards) {
			int p1 = (myPosition + 1) % 3;
			int p2 = (myPosition + 2) % 3;

			// 获取该牌在两个对手手中的概率
			double prob1 = CardTracker::getCardProbability(p1, c);
			double prob2 = CardTracker::getCardProbability(p2, c);

			// 如果是地主，且该牌是底牌，强制分给地主
			if (landlordPublicCards.count(c)) {
				state.playerCards[landlordPosition].insert(c);
				continue;
			}

			// 依据概率权重进行分配
			if ((double)rand() / RAND_MAX < (prob1 / (prob1 + prob2 + 1e-6))) {
				if (state.playerCards[p1].size() < state.cardRemaining[p1])
					state.playerCards[p1].insert(c);
				else
					state.playerCards[p2].insert(c);
			} else {
				if (state.playerCards[p2].size() < state.cardRemaining[p2])
					state.playerCards[p2].insert(c);
				else
					state.playerCards[p1].insert(c);
			}
		}
	}

	// 【新增】智能模拟出牌（替代完全随机）
	CardCombo simulateSmartMove(const GameState& state) {
		int currentPlayer = state.currentPlayer;
		const set<Card>& hand = state.playerCards[currentPlayer];

		if (hand.empty()) return CardCombo();

		// 1. 尝试直接出完（斩杀检测）
		if (state.cardRemaining[currentPlayer] <= 6) {
			vector<Card> allCards(hand.begin(), hand.end());
			CardCombo finish(allCards.begin(), allCards.end());
			if (finish.comboType != CardComboType::INVALID) {
				if (state.lastValidCombo.comboType == CardComboType::PASS || 
					state.lastValidCombo.canBeBeatenBy(finish)) {
					return finish;
				}
			}
		}

		// 2. 主动出牌模拟
		if (state.lastValidCombo.comboType == CardComboType::PASS) {
			// 农民配合：如果队友只剩 1-2 张，尝试出最小单张喂牌
			if (currentPlayer != state.landlordPosition) {
				int partner = (currentPlayer == 1) ? 2 : 1;
				if (state.cardRemaining[partner] <= 2) {
					Card minC = *hand.begin();
					return CardCombo(&minC, &minC + 1);
				}
			}
			
			// 正常贪心：优先出长组合（如顺子），没有则出最小单牌
			HandAnalysis simAnalysis;
			// (此处简化分析逻辑，实际调用类内分析函数)
			Card minC = *hand.begin();
			return CardCombo(&minC, &minC + 1);
		}

		// 3. 被动跟牌模拟
		CardCombo validMove = state.lastValidCombo.findFirstValid(hand.begin(), hand.end());
		
		if (validMove.comboType != CardComboType::INVALID) {
			// 农民协同：不压队友的大牌
			if (currentPlayer != state.landlordPosition) {
				int lastPlayer = (currentPlayer - 1 + 3) % 3;
				if (lastPlayer != state.landlordPosition && state.lastValidCombo.comboLevel >= 10) {
					return CardCombo(); // PASS
				}
			}

			// 风险评估：如果对方牌还很多，不轻易交炸弹
			if (validMove.comboType == CardComboType::BOMB || validMove.comboType == CardComboType::ROCKET) {
				int opponentPos = (currentPlayer == state.landlordPosition) ? 1 : state.landlordPosition;
				if (state.cardRemaining[opponentPos] > 10 && rand() % 100 < 80) {
					return CardCombo(); // 80% 概率保留炸弹
				}
			}
			
			return validMove;
		}

		return CardCombo(); // 无法跟牌
	}
	// CardCombo simulateSmartMove(const GameState& state) {
	// 	int currentPlayer = state.currentPlayer;
	// 	const set<Card>& hand = state.playerCards[currentPlayer];

	// 	if (hand.empty()) {
	// 		return CardCombo(); // 没牌了，过牌
	// 	}

	// 	// === 主动出牌阶段 ===
	// 	if (state.lastValidCombo.comboType == CardComboType::PASS) {
	// 		return simulateActivePlay(state, hand);
	// 	}

	// 	// === 跟牌阶段 ===
	// 	return simulateFollowPlay(state, hand);
	// }

	// 模拟主动出牌（优化版 - 减少不必要的计算）
	CardCombo simulateActivePlay(const GameState& state, const set<Card>& hand) const {
		int remainingCards = state.cardRemaining[state.currentPlayer];

		// 【剪枝1】剩余牌少，尝试直接出完
		if (remainingCards <= 2 && !hand.empty()) {
			vector<Card> allCards(hand.begin(), hand.end());
			CardCombo finishCombo(allCards.begin(), allCards.end());
			if (finishCombo.comboType != CardComboType::INVALID) {
				return finishCombo;
			}
		}

		// 【优化】直接出第一张牌，避免统计手牌结构
		if (!hand.empty()) {
			Card firstCard = *hand.begin();
			return CardCombo(&firstCard, &firstCard + 1);
		}

		return CardCombo();
	}

	// 模拟跟牌（优化版 - 简化概率计算）
	CardCombo simulateFollowPlay(const GameState& state, const set<Card>& hand) const {
		int playerPos = state.currentPlayer;
		int remainingCards = state.cardRemaining[playerPos];

		// 1. 根据剩余牌数决定跟牌概率
		int passThreshold = 50; // 默认50%过牌概率

		if (remainingCards <= 3) {
			passThreshold = 20; // 剩余牌少，积极出牌（20%过牌）
		}
		else if (remainingCards <= 5) {
			passThreshold = 30; // 中等牌数（30%过牌）
		}
		else if (remainingCards >= 10) {
			passThreshold = 70; // 牌多，保守（70%过牌）
		}

		// 【优化】简化关键局面判断
		bool mustFollow = (playerPos == state.landlordPosition) ?
			(state.cardRemaining[1] <= 2 || state.cardRemaining[2] <= 2) :
			(state.cardRemaining[state.landlordPosition] <= 2);

		// 3. 根据概率决定是否过牌
		if (!mustFollow && (rand() % 100) < passThreshold) {
			return CardCombo(); // 过牌
		}

		// 4. 尝试找合法跟牌
		CardCombo validFollow = state.lastValidCombo.findFirstValid(
			hand.begin(), hand.end());

		if (validFollow.comboType != CardComboType::INVALID) {
			// 5. 如果是炸弹/火箭，谨慎使用
			if (validFollow.comboType == CardComboType::BOMB ||
				validFollow.comboType == CardComboType::ROCKET) {

				// 只在关键时刻使用
				if (remainingCards <= 3) {
					return validFollow; // 自己快赢了，可以用
				}

				// 70%概率保留炸弹
				if ((rand() % 100) < 70) {
					return CardCombo(); // 保留
				}
				return validFollow;
			}

			return validFollow; // 正常跟牌
		}

		// 没找到合法跟牌，过牌
		return CardCombo();
	}

	// 【已废弃】旧版本生成对手牌函数，已被优化版本替代
	// 保留以防需要回退

	// 应用动作到状态
	void applyMove(GameState& state, const CardCombo& move) {
		if (move.comboType == CardComboType::PASS ||
			move.comboType == CardComboType::INVALID) {
			return;
		}

		// 更新手牌
		for (Card c : move.cards) {
			state.playerCards[state.currentPlayer].erase(c);
		}

		// 更新剩余牌数
		state.cardRemaining[state.currentPlayer] -= move.cards.size();
	}

	// 评估游戏状态：返回当前玩家的分数 (0.0-1.0)
	// 【增强版】：结合剩余牌数和手牌质量评估
	// double evaluateGameState(const GameState& state) {
	// 	// 如果游戏结束
	// 	if (state.isTerminal()) {
	// 		int winner = state.getWinner();
	// 		if (winner == 0) {
	// 			// 地主赢
	// 			return (myPosition == landlordPosition) ? 1.0 : 0.0;
	// 		}
	// 		else if (winner == 1) {
	// 			// 农民赢
	// 			return (myPosition != landlordPosition) ? 1.0 : 0.0;
	// 		}
	// 	}

	// 	// 游戏未结束，综合评估
	// 	double myScore = 0.5;

	// 	// === 1. 剩余牌数评估 (40%权重) ===
	// 	double cardCountScore = 0.5;

	// 	if (myPosition == landlordPosition) {
	// 		// 地主：对比自己和农民的牌数
	// 		int farmerMinCards = std::min(state.cardRemaining[1], state.cardRemaining[2]);
	// 		if (state.cardRemaining[myPosition] < farmerMinCards) {
	// 			cardCountScore = 0.7; // 地主优势
	// 		}
	// 		else if (state.cardRemaining[myPosition] > farmerMinCards + 5) {
	// 			cardCountScore = 0.3; // 地主劣势
	// 		}
	// 	}
	// 	else {
	// 		// 农民：对比队友和地主的牌数
	// 		int partnerPos = (myPosition == 1) ? 2 : 1;
	// 		int ourMinCards = std::min(state.cardRemaining[myPosition],
	// 			state.cardRemaining[partnerPos]);
	// 		if (ourMinCards < state.cardRemaining[landlordPosition]) {
	// 			cardCountScore = 0.7; // 农民优势
	// 		}
	// 		else if (ourMinCards > state.cardRemaining[landlordPosition] + 5) {
	// 			cardCountScore = 0.3; // 农民劣势
	// 		}
	// 	}

	// 	// === 2. 手牌质量评估 (60%权重) ===
	// 	// 利用已有的evaluateRemainingHandQuality函数
	// 	double handQualityScore = 0.5;

	// 	if (!state.playerCards[myPosition].empty()) {
	// 		int quality = evaluateRemainingHandQuality(state.playerCards[myPosition]);

	// 		// 将质量分数映射到0.0-1.0范围
	// 		// quality范围大约为-100到+200
	// 		if (quality > 100) {
	// 			handQualityScore = 0.9; // 手牌质量极优
	// 		}
	// 		else if (quality > 50) {
	// 			handQualityScore = 0.75; // 手牌质量优
	// 		}
	// 		else if (quality > 0) {
	// 			handQualityScore = 0.6; // 手牌质量中等
	// 		}
	// 		else if (quality > -50) {
	// 			handQualityScore = 0.4; // 手牌质量较差
	// 		}
	// 		else {
	// 			handQualityScore = 0.2; // 手牌质量很差
	// 		}
	// 	}

	// 	// 综合评估：牌数40% + 质量60%
	// 	myScore = cardCountScore * 0.4 + handQualityScore * 0.6;

	// 	return myScore;
	// }

	// 优化后的局势评估函数：引入农民协同与身份权重
	double evaluateGameState(const GameState& state) {
		// 1. 终端节点评估：胜负已分
		if (state.isTerminal()) {
			int winner = state.getWinner();
			if (myPosition == landlordPosition) {
				return (winner == 0) ? 1.0 : 0.0; // 我是地主，地主赢得满分
			} else {
				return (winner == 1) ? 1.0 : 0.0; // 我是农民，只要农民方赢就得满分
			}
		}

		// 2. 非终端节点：根据手牌质量与剩余牌数评估
		// 计算我方的动态评分
		int myQuality = evaluateRemainingHandQuality(state.playerCards[myPosition]);
		double score = 0.0;

		if (myPosition == landlordPosition) {
			// --- 地主评估逻辑 ---
			// 对比两个农民中牌最少的那个（主要威胁）
			int minFarmerCards = std::min(state.cardRemaining[1], state.cardRemaining[2]);
			score = myQuality * 1.0 - (20 - minFarmerCards) * 15.0; 
		} else {
			// --- 农民评估逻辑 ---
			int partnerPos = (myPosition == 1) ? 2 : 1;
			int partnerQuality = evaluateRemainingHandQuality(state.playerCards[partnerPos]);
			
			// 农民评分 = 自己的质量 + 队友的质量 (协同效应)
			// 同时根据地主剩余牌数增加压力感
			score = (myQuality + partnerQuality) * 0.8 + (state.cardRemaining[landlordPosition] * 20.0);
			
			// 特殊：如果队友牌很少，进入“全力保送模式”
			if (state.cardRemaining[partnerPos] <= 2) {
				score += 200.0; 
			}
		}

		// 3. 将原始分值映射到 0.0 ~ 1.0 之间 (使用 Sigmoid 函数)
		// 映射中心点设为 0 附近，确保灵敏度
		return 1.0 / (1.0 + exp(-score / 150.0));
	}
	// 传统跟牌策略（作为fallback）
	CardCombo followPlay() {
		vector<CardCombo> validPlays = findAllValidPlays();

		if (validPlays.empty()) {
			return CardCombo(); // 过牌
		}

		// 根据情况选择最优跟牌
		HandAnalysis analysis = analyzeHand();

		// 如果对方是地主且出的牌很大，考虑不跟
		int lastPlayerPos = (myPosition - 1 + PLAYER_COUNT) % PLAYER_COUNT;
		if (lastPlayerPos == landlordPosition &&
			lastValidCombo.getWeight() >= 10) {
			// 评估是否值得压牌
			if (!shouldBeatLandlord(analysis)) {
				return CardCombo(); // 过牌
			}
		}

		// 选择最优跟牌
		return selectBestFollowPlay(validPlays, analysis);
	}

	// 寻找所有合法出牌（优化版 - 使用缓存的分析结果）
	vector<CardCombo> findAllValidPlays() {
		vector<CardCombo> validPlays;
		validPlays.reserve(10); // 【优化】预分配空间
		HandAnalysis analysis = analyzeHand(); // 使用缓存版本

		// 首先尝试跟同类型牌
		CardCombo sameType = lastValidCombo.findFirstValid(myCards.begin(), myCards.end());
		if (sameType.comboType != CardComboType::INVALID) {
			validPlays.push_back(sameType);
		}

		// 确定主要对手
		int opponentPos = (myPosition == landlordPosition) ? 1 : landlordPosition;
		int opponentCards = cardRemaining[opponentPos];

		// 【优化】简化炸弹决策逻辑
		bool shouldConsiderBomb = (opponentCards <= 5) || validPlays.empty() ||
			(myPosition != landlordPosition && cardRemaining[landlordPosition] <= 3);

		if (shouldConsiderBomb) {
			// 【优化】使用analysis.bombs遍历炸弹
			for (Level l = 0; l <= MAX_LEVEL; l++) {
				if (analysis.counts[l] == 4) {
					vector<Card> bombCards;
					bombCards.reserve(4);
					for (Card c : myCards) {
						if (card2level(c) == l) {
							bombCards.push_back(c);
							if (bombCards.size() == 4) break; // 【剪枝】找到4张即退出
						}
					}
					if (bombCards.size() == 4) {
						CardCombo bomb(bombCards.begin(), bombCards.end());
						if (lastValidCombo.canBeBeatenBy(bomb)) {
							validPlays.push_back(bomb);
						}
					}
				}
			}
			// 【优化】简化火箭判断
			if (analysis.hasRocket && (opponentCards <= 3 || (validPlays.empty() && opponentCards <= 8))) {
				Card rocket[] = { card_joker, card_JOKER };
				validPlays.push_back(CardCombo(rocket, rocket + 2));
			}
		}

		return validPlays;
	}

	// 帮助队友的出牌策略
	CardCombo findHelperPlay(const HandAnalysis& analysis) {
		// 出大牌帮队友接牌权

		// 出最大的单张
		if (!analysis.singleCards.empty()) {
			Level maxSingle = *std::max_element(analysis.singleCards.begin(), analysis.singleCards.end());
			if (maxSingle >= 8) { // J以上
				for (Card c : myCards) {
					if (card2level(c) == maxSingle) {
						return CardCombo(&c, &c + 1);
					}
				}
			}
		}

		// 出最大的对子
		if (!analysis.pairs.empty()) {
			Level maxPair = *std::max_element(analysis.pairs.begin(), analysis.pairs.end());
			if (maxPair >= 8) {
				vector<Card> pairCards;
				for (Card c : myCards) {
					if (card2level(c) == maxPair && pairCards.size() < 2) {
						pairCards.push_back(c);
					}
				}
				if (pairCards.size() == 2) {
					return CardCombo(pairCards.begin(), pairCards.end());
				}
			}
		}

		return findMinimalPlay(analysis);
	}

	// 最小出牌策略（保留实力）- 修复版本
	CardCombo findMinimalPlay(const HandAnalysis& analysis) {
		// 优先出小单张
		if (!analysis.singleCards.empty()) {
			Level minSingle = *std::min_element(analysis.singleCards.begin(), analysis.singleCards.end());
			for (Card c : myCards) {
				if (card2level(c) == minSingle) {
					return CardCombo(&c, &c + 1);
				}
			}
		}

		// 出小对子
		if (!analysis.pairs.empty()) {
			Level minPair = *std::min_element(analysis.pairs.begin(), analysis.pairs.end());
			vector<Card> pairCards;
			for (Card c : myCards) {
				if (card2level(c) == minPair && pairCards.size() < 2) {
					pairCards.push_back(c);
				}
			}
			if (pairCards.size() == 2) {
				return CardCombo(pairCards.begin(), pairCards.end());
			}
		}

		// 出小三张
		if (!analysis.triples.empty()) {
			Level minTriple = *std::min_element(analysis.triples.begin(), analysis.triples.end());
			vector<Card> tripleCards;
			for (Card c : myCards) {
				if (card2level(c) == minTriple && tripleCards.size() < 3) {
					tripleCards.push_back(c);
				}
			}
			if (tripleCards.size() == 3) {
				return CardCombo(tripleCards.begin(), tripleCards.end());
			}
		}

		// 尝试找最小的顺子
		vector<Card> minStraight = findMinimalStraight(analysis);
		if (!minStraight.empty()) {
			return CardCombo(minStraight.begin(), minStraight.end());
		}

		// 如果以上都不行，强制出最小的牌（确保不会PASS）
		if (!myCards.empty()) {
			Card minCard = *myCards.begin();
			return CardCombo(&minCard, &minCard + 1);
		}

		// 理论上不会执行到这里，因为手牌不可能为空
		return CardCombo();
	}

	// 选择最优跟牌
	CardCombo selectBestFollowPlay(const vector<CardCombo>& validPlays, const HandAnalysis& analysis) {
		CardCombo bestPlay;
		int bestScore = -1;

		for (const CardCombo& play : validPlays) {
			int score = evaluatePlay(play, analysis);
			if (score > bestScore) {
				bestScore = score;
				bestPlay = play;
			}
		}

		return bestPlay;
	}

		// 优化后的手牌结构质量评估：轮次模型
	int evaluateRemainingHandQuality(const set<Card>& remainingCards) const {
		if (remainingCards.empty()) return 1000;

		short counts[MAX_LEVEL + 1] = { 0 };
		for (Card c : remainingCards) {
			counts[card2level(c)]++;
		}

		int turns = 0;          // 预估跑完手牌需要的轮次
		int controlPoints = 0;  // 预估能拿回球权的控制力

		// 1. 计算控制力 (Control Points)
		// 王炸
		if (counts[level_joker] && counts[level_JOKER]) controlPoints += 150;
		// 炸弹
		for (int l = 0; l < level_joker; l++) {
			if (counts[l] == 4) controlPoints += 100;
		}
		// 大牌控制 (2, 王, A)
		controlPoints += counts[level_JOKER] * 60;
		controlPoints += counts[level_joker] * 40;
		controlPoints += counts[12] * 30; // 2
		controlPoints += counts[11] * 15; // A

		// 2. 预估最小轮次 (Turns) - 粗略贪心扫描
		short tempCounts[MAX_LEVEL + 1];
		memcpy(tempCounts, counts, sizeof(counts));

		// 优先减去长组合（顺子、飞机）
		// 顺子扫描
		for (int len = 12; len >= 5; len--) {
			for (int start = 0; start <= MAX_STRAIGHT_LEVEL - len + 1; start++) {
				bool ok = true;
				for (int i = 0; i < len; i++) if (tempCounts[start + i] == 0) ok = false;
				if (ok) {
					turns++;
					for (int i = 0; i < len; i++) tempCounts[start + i]--;
					start--; // 再次检查同位置
				}
			}
		}

		// 扫描三条/飞机
		for (int l = 0; l <= MAX_LEVEL; l++) {
			if (tempCounts[l] >= 3) {
				turns++;
				tempCounts[l] -= 3;
			}
		}
		// 扫描对子
		for (int l = 0; l <= MAX_LEVEL; l++) {
			if (tempCounts[l] >= 2) {
				turns++;
				tempCounts[l] -= 2;
			}
		}
		// 扫描单张
		for (int l = 0; l <= MAX_LEVEL; l++) {
			if (tempCounts[l] >= 1) {
				turns++;
				tempCounts[l] -= 1;
			}
		}

		// 核心评分逻辑：控制力抵消轮次负担
		// 质量 = 基础分 + 控制力得分 - 轮次惩罚 - 冗余牌惩罚
		int quality = controlPoints - (turns * 45) - (remainingCards.size() * 5);
		
		return quality;
	}
	// // 评估剩余手牌的可出性（手牌结构质量）
	// // 【增强版】：明确检测牌型被拆散情况
	// int evaluateRemainingHandQuality(const set<Card>& remainingCards) const {
	// 	if (remainingCards.empty()) {
	// 		return 1000; // 没有剩余牌，最优情况
	// 	}

	// 	int quality = 0;
	// 	short counts[MAX_LEVEL + 1] = { 0 };

	// 	// 统计剩余手牌的等级分布
	// 	for (Card c : remainingCards) {
	// 		counts[card2level(c)]++;
	// 	}

	// 	// === 1. 完整牌型加分（容易出完）===

	// 	// 1.1 炸弹/四条（+40分）
	// 	for (Level l = 0; l <= MAX_LEVEL; l++) {
	// 		if (counts[l] == 4) {
	// 			quality += 40;
	// 		}
	// 	}

	// 	// 1.2 三条（+25分）
	// 	for (Level l = 0; l <= MAX_LEVEL; l++) {
	// 		if (counts[l] == 3) {
	// 			quality += 25;
	// 		}
	// 	}

	// 	// 1.3 对子（+15分）
	// 	for (Level l = 0; l <= MAX_LEVEL; l++) {
	// 		if (counts[l] == 2) {
	// 			quality += 15;
	// 		}
	// 	}

	// 	// 1.4 王炸（+50分）
	// 	if (counts[level_joker] > 0 && counts[level_JOKER] > 0) {
	// 		quality += 50;
	// 	}

	// 	// === 2. 顺子潜力加分 ===

	// 	// 2.1 检测单顺潜力（5张及以上连续）
	// 	int straightLength = 0;
	// 	int maxStraightLength = 0;
	// 	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
	// 		if (counts[l] >= 1) {
	// 			straightLength++;
	// 			if (straightLength >= 5) {
	// 				maxStraightLength = std::max(maxStraightLength, straightLength);
	// 			}
	// 		}
	// 		else {
	// 			straightLength = 0;
	// 		}
	// 	}
	// 	if (maxStraightLength >= 5) {
	// 		quality += maxStraightLength * 5; // 每张顺子牌+5分
	// 	}

	// 	// 2.2 检测双顺潜力（3对及以上连续）
	// 	int pairStraightLength = 0;
	// 	int maxPairStraightLength = 0;
	// 	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
	// 		if (counts[l] >= 2) {
	// 			pairStraightLength++;
	// 			if (pairStraightLength >= 3) {
	// 				maxPairStraightLength = std::max(maxPairStraightLength, pairStraightLength);
	// 			}
	// 		}
	// 		else {
	// 			pairStraightLength = 0;
	// 		}
	// 	}
	// 	if (maxPairStraightLength >= 3) {
	// 		quality += maxPairStraightLength * 8; // 每对连对+8分
	// 	}

	// 	// 2.3 检测飞机潜力（2个及以上三条连续）
	// 	int tripleStraightLength = 0;
	// 	int planeCount = 0;  // 飞机数量
	// 	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
	// 		if (counts[l] >= 3) {
	// 			tripleStraightLength++;
	// 		}
	// 		else {
	// 			if (tripleStraightLength >= 2) {
	// 				quality += tripleStraightLength * 15; // 飞机潜力
	// 				planeCount++;
	// 			}
	// 			tripleStraightLength = 0;
	// 		}
	// 	}
	// 	if (tripleStraightLength >= 2) {
	// 		quality += tripleStraightLength * 15;
	// 		planeCount++;
	// 	}

	// 	// === 3. 散牌惩罚（单张越多越难出） ===
	// 	int singleCount = 0;
	// 	for (Level l = 0; l <= MAX_LEVEL; l++) {
	// 		if (counts[l] == 1) {
	// 			singleCount++;
	// 		}
	// 	}
	// 	// 每张散牌-10分（散牌是负担）
	// 	quality -= singleCount * 10;

	// 	// === 4. 手牌数量惩罚（牌越多越难出完） ===
	// 	quality -= remainingCards.size() * 3;

	// 	// === 5. 特殊情况：2和王的散牌额外惩罚 ===
	// 	// 2和王作为散牌很难配合出
	// 	if (counts[12] == 1) quality -= 15; // 单张2
	// 	if (counts[level_joker] == 1 && counts[level_JOKER] == 0) quality -= 15; // 单张小王
	// 	if (counts[level_JOKER] == 1 && counts[level_joker] == 0) quality -= 15; // 单张大王

	// 	// === 6. 【新增】被拆散牌型的重度惩罚 ===
	// 	// 检测是否有“被拆散”的情况（从完整牌型变成残缺）

	// 	// 6.1 检测被拆散的飞机（有孤立的3条）
	// 	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
	// 		if (counts[l] == 3) {
	// 			// 检查相邻是否也是3条，如果不是，说明被拆散了
	// 			bool hasNeighbor = false;
	// 			if (l > 0 && counts[l - 1] >= 3) hasNeighbor = true;
	// 			if (l < MAX_STRAIGHT_LEVEL && counts[l + 1] >= 3) hasNeighbor = true;

	// 			if (!hasNeighbor) {
	// 				// 孤立的3条，可能是飞机被拆散！
	// 				quality -= 35;  // 重度惩罚！
	// 			}
	// 		}
	// 	}

	// 	// 6.2 检测被拆散的连对（有孤立的对子）
	// 	for (Level l = 0; l <= MAX_STRAIGHT_LEVEL; l++) {
	// 		if (counts[l] == 2) {
	// 			// 检查是否是连续对子的一部分
	// 			int consecutivePairs = 1;

	// 			// 向前检查
	// 			for (Level prev = l - 1; prev >= 0 && counts[prev] >= 2; prev--) {
	// 				consecutivePairs++;
	// 			}

	// 			// 向后检查
	// 			for (Level next = l + 1; next <= MAX_STRAIGHT_LEVEL && counts[next] >= 2; next++) {
	// 				consecutivePairs++;
	// 			}

	// 			// 如果只有1-2个连续对子，可能是连对被拆散
	// 			if (consecutivePairs == 2) {
	// 				quality -= 20;  // 中度惩罚
	// 			}
	// 			else if (consecutivePairs == 1) {
	// 				// 孤立的对子，可能是3对连对被拆成单个
	// 				// 但也可能本来就是单个对子，轻度惩罚
	// 				quality -= 8;
	// 			}
	// 		}
	// 	}

	// 	// 6.3 【关键修复】检测被拆散的炸弹（有3张或更少）
	// 	// 炸弹被拆散是最严重的问题！
	// 	for (Level l = 0; l <= MAX_LEVEL; l++) {
	// 		if (counts[l] == 3) {
	// 			// 有3张相同，可能是炸弹被拆成了3条！
	// 			// 需要检查原始手牌是否有4张
	// 			// 注意：这里无法直接访问原始手牌，但可以通过逻辑推断
	// 			// 如果剩余手牌只有3张，且不是飞机的一部分，很可能是炸弹被拆

	// 			// 检查是否是飞机的一部分
	// 			bool isPartOfPlane = false;
	// 			if (l > 0 && counts[l - 1] >= 3) isPartOfPlane = true;
	// 			if (l < MAX_STRAIGHT_LEVEL && counts[l + 1] >= 3) isPartOfPlane = true;

	// 			if (!isPartOfPlane) {
	// 				// 孤立的3条，可能是炸弹被拆成了3条！
	// 				// 也可能是飞机被拆散，已经在60.1处理
	// 				// 这里重点判断炸弹被拆
	// 				// 无法确定是炸弹还是飞机，但都应该惩罚（已在60.1惩罚-35分）
	// 			}
	// 		}
	// 		else if (counts[l] == 2) {
	// 			// 有2张相同，可能是炸弹被拆成了1对！
	// 			// 这是最严重的情况！

	// 			// 检查是否是连对的一部分
	// 			bool isPartOfPairStraight = false;
	// 			int consecutivePairs = 1;

	// 			// 向前检查
	// 			for (Level prev = l - 1; prev >= 0 && counts[prev] >= 2; prev--) {
	// 				consecutivePairs++;
	// 			}

	// 			// 向后检查
	// 			for (Level next = l + 1; next <= MAX_STRAIGHT_LEVEL && counts[next] >= 2; next++) {
	// 				consecutivePairs++;
	// 			}

	// 			if (consecutivePairs >= 3) {
	// 				isPartOfPairStraight = true;
	// 			}

	// 			if (!isPartOfPairStraight) {
	// 				// 孤立的对子，可能是炸弹被拆成了2张！
	// 				// 极度惩罚！
	// 				quality -= 50;  // 拆炸弹成对子，极度惩罚！
	// 			}
	// 		}
	// 		else if (counts[l] == 1) {
	// 			// 有1张，可能是炸弹被拆成了1张！
	// 			// 这是灵度惩罚，因为也可能本来就是单张
	// 			// 已经在第3节惩罚过散牌，这里额外惩罚
	// 			// 但无法确定是否是炸弹被拆，暂不额外惩罚
	// 		}
	// 	}

	// 	return quality;
	// }

	// 计算出牌后的剩余手牌
	set<Card> getRemainingCards(const CardCombo& play) {
		set<Card> remaining = myCards;
		for (Card c : play.cards) {
			remaining.erase(c);
		}
		return remaining;
	}

	// 【新增】评估出牌后的控制权能力
	// 返回值：能否多次夺回牌权的概率评估
	int evaluateControlPower(const CardCombo& play, const set<Card>& remainingCards) const {
		if (remainingCards.empty()) {
			return 100; // 出完了，最优
		}

		int controlPower = 0;
		short counts[MAX_LEVEL + 1] = { 0 };

		// 统计剩余手牌
		for (Card c : remainingCards) {
			counts[card2level(c)]++;
		}

		// === 1. 检测能否接回同类型牌 ===

		// 1.1 如果我出的是单张
		if (play.comboType == CardComboType::SINGLE) {
			// 检查剩余手牌中有多少大于这张牌的单张
			int biggerSingles = 0;
			for (Level l = play.comboLevel + 1; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 1) biggerSingles++;
			}

			// 每有一张更大的单牌，+10分
			controlPower += biggerSingles * 10;

			// 特别检查：是否有大牌（J以上）
			int bigCards = 0;
			for (Level l = 9; l <= MAX_LEVEL; l++) { // J(9)到大王
				if (counts[l] >= 1) bigCards++;
			}
			if (bigCards >= 2) controlPower += 15; // 有2张以上大牌

		}
		// 1.2 如枟我出的是对子
		else if (play.comboType == CardComboType::PAIR) {
			// 检查剩余手牌中有多少更大的对子
			int biggerPairs = 0;
			for (Level l = play.comboLevel + 1; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 2) biggerPairs++;
			}

			// 每有一对更大的对子，+15分
			controlPower += biggerPairs * 15;

			// 特别检查：是否有10/J/Q/K/A/2的对子
			int bigPairs = 0;
			for (Level l = 8; l <= 12; l++) { // 10(7)到2(12)
				if (counts[l] >= 2) bigPairs++;
			}
			if (bigPairs >= 1) controlPower += 20; // 有大对子

		}
		// 1.3 如果我出的是顺子
		else if (play.comboType == CardComboType::STRAIGHT) {
			// 检查是否有更大的顺子或炸弹
			int straightLen = play.cards.size();

			// 检查是否能组成更大的同长度顺子
			bool hasBiggerStraight = false;
			for (Level start = play.comboLevel + 1; start <= MAX_STRAIGHT_LEVEL - straightLen + 1; start++) {
				bool canForm = true;
				for (Level l = start; l < start + straightLen; l++) {
					if (counts[l] < 1) {
						canForm = false;
						break;
					}
				}
				if (canForm) {
					hasBiggerStraight = true;
					break;
				}
			}

			if (hasBiggerStraight) {
				controlPower += 25; // 有更大的顺子
			}
			else {
				// 没有更大顺子，重度惩罚！
				controlPower -= 40; // 关键惩罚！
			}
		}
		// 1.4 其他牌型（三条、连对等）
		else if (play.comboType == CardComboType::TRIPLET) {
			// 检查是否有更大的三条
			int biggerTriplets = 0;
			for (Level l = play.comboLevel + 1; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 3) biggerTriplets++;
			}
			controlPower += biggerTriplets * 15;
		}
		// 1.5 三带一
		else if (play.comboType == CardComboType::TRIPLET1) {
			// 检查是否有更大的三条（三带一主要看三条）
			int biggerTriplets = 0;
			for (Level l = play.comboLevel + 1; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 3) biggerTriplets++;
			}
			controlPower += biggerTriplets * 15;

			// 检查是否有足够的单张做带牌
			int availableSingles = 0;
			for (Level l = 0; l <= MAX_LEVEL; l++) {
				if (counts[l] == 1) availableSingles++;
				else if (counts[l] >= 2) availableSingles++; // 对子/三条也可拆出单张
			}
			if (availableSingles >= 1) controlPower += 10; // 有带牌
		}
		// 1.6 三带二
		else if (play.comboType == CardComboType::TRIPLET2) {
			// 检查是否有更大的三条
			int biggerTriplets = 0;
			for (Level l = play.comboLevel + 1; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 3) biggerTriplets++;
			}
			controlPower += biggerTriplets * 15;

			// 检查是否有足够的对子做带牌
			int availablePairs = 0;
			for (Level l = 0; l <= MAX_LEVEL; l++) {
				if (counts[l] >= 2) availablePairs++;
			}
			if (availablePairs >= 1) controlPower += 10; // 有带牌
		}
		// 1.7 连对
		else if (play.comboType == CardComboType::STRAIGHT2) {
			// 检查是否有更大的同长度连对
			int pairLen = play.cards.size() / 2; // 连对的对数

			bool hasBiggerPairStraight = false;
			for (Level start = play.comboLevel + 1; start <= MAX_STRAIGHT_LEVEL - pairLen + 1; start++) {
				bool canForm = true;
				for (Level l = start; l < start + pairLen; l++) {
					if (counts[l] < 2) {
						canForm = false;
						break;
					}
				}
				if (canForm) {
					hasBiggerPairStraight = true;
					break; // 【剪枝】找到即退出
				}
			}

			controlPower += hasBiggerPairStraight ? 25 : -25;
		}
		// 1.8 飞机系列（飞机/飞机带小翼/飞机带大翼）- 优化版
		else if (play.comboType == CardComboType::PLANE ||
			play.comboType == CardComboType::PLANE1 ||
			play.comboType == CardComboType::PLANE2) {
			// 【优化】简化飞机长度计算
			int planeLen = (play.comboType == CardComboType::PLANE) ? play.cards.size() / 3 :
				(play.comboType == CardComboType::PLANE1) ? play.cards.size() / 4 :
				play.cards.size() / 5;

			bool hasBiggerPlane = false;
			for (Level start = play.comboLevel + 1; start <= MAX_STRAIGHT_LEVEL - planeLen + 1; start++) {
				if (counts[start] < 3) continue; // 【剪枝】早期退出

				bool canForm = true;
				for (Level l = start + 1; l < start + planeLen; l++) {
					if (counts[l] < 3) {
						canForm = false;
						break;
					}
				}
				if (canForm) {
					hasBiggerPlane = true;
					break; // 【剪枝】找到即退出
				}
			}

			controlPower += hasBiggerPlane ? 30 : -35;
		}
		// 1.9 四带二系列（四带两只/四带两对）
		else if (play.comboType == CardComboType::QUADRUPLE2 ||
			play.comboType == CardComboType::QUADRUPLE4) {
			// 四带二本质上是炸弹，只能用炸弹/火箭接
			// 已经在后面的炸弹检测中处理
			// 这里不额外加分，因为四带二很难被接回
			controlPower += 0; // 四带二很强，不需要额外补偿
		}

		// === 2. 炸弹/火箭作为终极控制力 ===

		// 2.1 炸弹
		int bombCount = 0;
		for (Level l = 0; l <= MAX_LEVEL; l++) {
			if (counts[l] == 4) bombCount++;
		}
		controlPower += bombCount * 50; // 每个炸弹+50分

		// 2.2 火箭
		if (counts[level_joker] > 0 && counts[level_JOKER] > 0) {
			controlPower += 60; // 火箭+60分
		}

		// === 3. 大牌保障 ===
		// 检查是否有够多的2、A、王等大牌
		int superCards = 0;
		if (counts[12] > 0) superCards += counts[12]; // 2
		if (counts[11] > 0) superCards += counts[11]; // A
		if (counts[level_joker] > 0) superCards++; // 小王
		if (counts[level_JOKER] > 0) superCards++; // 大王

		if (superCards >= 3) {
			controlPower += 15; // 有足够的大牌
		}

		return controlPower;
	}

	// 评估出牌分数（增强版：考虑剩余手牌结构 + 减少重复计算）
	int evaluatePlay(const CardCombo& play, const HandAnalysis& analysis) const {
		int score = 0;

		// === 1. 基础牌型权重 ===
		score += play.getWeight();

		// === 2. 消耗手牌数量奖励（但不过度奖励）===
		// 【优化】降低牌数奖励，防止盲目追求出大牌
		int cardCountBonus = 0;
		if (play.cards.size() <= 2) {
			cardCountBonus = play.cards.size() * 2;  // 小牌型：每张+2分
		}
		else if (play.cards.size() <= 5) {
			cardCountBonus = 4 + (play.cards.size() - 2);  // 3-5张：渐进式增长
		}
		else {
			// 【关键优化】大牌型（>5张）不再线性增长，防止顺子得分过高
			cardCountBonus = 7 + (play.cards.size() - 5) / 2;  // 6张以上：缓慢增长
		}
		score += cardCountBonus;

		// === 3. 如果出的是小牌，加分（保留大牌）===
		if (play.comboLevel <= 6) {
			score += 5;
		}

		// === 4. 炸弹/火箭谨慎使用 ===
		if (play.comboType == CardComboType::BOMB ||
			play.comboType == CardComboType::ROCKET) {

			// 确定主要对手（地主或对手农民）
			int opponentPos = (myPosition == landlordPosition) ? 1 : landlordPosition;
			int opponentCards = cardRemaining[opponentPos];

			// 根据对手剩余牌数量化评估
			if (opponentCards <= 2) {
				// 对手报单/报双，必须使用炸弹阻击
				score += 50;
			}
			else if (opponentCards >= 3 && opponentCards <= 5) {
				// 对手3-5张牌，积极使用炸弹
				score += 30;
			}
			else if (opponentCards >= 6 && opponentCards <= 10) {
				// 对手6-10张牌，谨慎使用
				score += 5;
			}
			else {
				// 对手>10张牌，保留炸弹
				score -= 20;
			}

			// 如果是农民且地主快赢了，额外加分
			if (myPosition != landlordPosition && cardRemaining[landlordPosition] <= 5) {
				score += 20;
			}

			// 火箭比炸弹更珍贵，额外惩罚
			if (play.comboType == CardComboType::ROCKET) {
				score -= 10;
			}
		}

		// 【优化】获取剩余手牌（避免拷贝）
		set<Card> remainingCards = myCards;
		for (Card c : play.cards) {
			remainingCards.erase(c);
		}

		// === 5. 【新增】控制权能力评估 ===
		// 【关键优化】评估出牌后是否能夺回牌权
		int controlPower = evaluateControlPower(play, remainingCards);

		// 控制权占怵30%权重
		score += controlPower * 0.3;

		// === 6. 【核心优化】剩余手牌结构评估 ===
		// 【关键优化】增加到50%权重（从60%调整），让出空间给控制权
		int remainingQuality = evaluateRemainingHandQuality(remainingCards);

		// 剩余手牌质量占总分的重要权重（50%）
		score += remainingQuality * 0.5;  // 从0.6调整到0.5，让出空间给控制权

		// === 7. 特殊奖励：完美出牌（剩余手牌结构完整）===
		if (remainingQuality > 50) {
			// 剩余手牌结构很好（有完整牌型），额外奖励
			score += 40;  // 从30增加到40
		}

		// === 8. 【新增】顺子特殊惩罚：防止盲目偏好 ===
		if (play.comboType == CardComboType::STRAIGHT && play.cards.size() >= 7) {
			// 长顺子（≥7张）追加惩罚，除非剩余手牌质量极优
			if (remainingQuality < 80) {
				score -= 15;  // 惩罚长顺子
			}
		}

		// === 9. 【新增】对子/三条奖励：鼓励保留完整牌型 ===
		if (play.comboType == CardComboType::PAIR) {
			score += 3;  // 对子额外奖励
		}
		if (play.comboType == CardComboType::TRIPLET) {
			score += 5;  // 三条额外奖励
		}

		// === 10. 【关键优化】连对特别奖励 ===
		// 针对334455A小王这种情况，大力鼓励出连对
		if (play.comboType == CardComboType::STRAIGHT2) {
			// 连对是很好的牌型，能消耗多张牌且不拆散
			score += 15;  // 连对额外奖励

			// 如果连对后剩余手牌很少且质量好，额外奖励
			if (remainingCards.size() <= 3 && remainingQuality > 20) {
				score += 25;  // 大力鼓励！
			}
		}

		return score;
	}

	// 判断是否应该压地主
	bool shouldBeatLandlord(const HandAnalysis& analysis) {
		// 如果手牌很好，可以压
		if (analysis.totalScore >= 20) return true;

		// 如果地主牌很少，尽量压
		if (cardRemaining[landlordPosition] <= 5) return true;

		// 如果我有炸弹或火箭，可以压
		if (!analysis.bombs.empty() || analysis.hasRocket) return true;

		return false;
	}

	// 寻找最小的合法顺子（优化版 - 早期退出）
	vector<Card> findMinimalStraight(const HandAnalysis& analysis) const {
		// 【优化】寻找5张连续的单张，快速退出
		for (Level start = 0; start <= MAX_STRAIGHT_LEVEL - 4; start++) {
			// 【剪枝】先检查起点是否满足
			if (analysis.counts[start] < 1) continue;

			bool valid = true;
			for (Level l = start + 1; l < start + 5; l++) {
				if (analysis.counts[l] < 1) {
					valid = false;
					break;
				}
			}

			if (valid) {
				vector<Card> straight;
				straight.reserve(5);
				// 构建顺子
				for (Level l = start; l < start + 5; l++) {
					for (Card c : myCards) {
						if (card2level(c) == l &&
							std::find(straight.begin(), straight.end(), c) == straight.end()) {
							straight.push_back(c);
							break;
						}
					}
				}

				if (straight.size() == 5) {
					return straight;
				}
			}
		}

		return vector<Card>();
	}

	// 工具函数：寻找最长顺子（优化版）
	vector<Card> findLongestStraight(const HandAnalysis& analysis) const {
		vector<Card> bestStraight;
		int maxLength = 0;
		int bestStartLevel = -1;

		// 寻找最长连续单张序列（等级3-A，即0-11）
		for (Level start = 0; start <= MAX_STRAIGHT_LEVEL - 4; start++) {
			int length = 0;
			for (Level l = start; l <= MAX_STRAIGHT_LEVEL; l++) {
				if (analysis.counts[l] >= 1) {
					length++;
				}
				else {
					break;
				}
			}

			if (length >= 5 && length > maxLength) {
				maxLength = length;
				bestStartLevel = start;
			}
		}

		// 如果找到合适的顺子，构建牌组
		if (bestStartLevel != -1) {
			// 从最长顺子中取前5张（或者更长）
			int straightLength = std::min(maxLength, 12); // 顺子最多12张
			for (Level l = bestStartLevel; l < bestStartLevel + straightLength; l++) {
				// 找到该等级的一张牌
				for (Card c : myCards) {
					if (card2level(c) == l) {
						bestStraight.push_back(c);
						break; // 每个等级只取一张
					}
				}
			}
		}

		return bestStraight;
	}

	vector<Card> findTripleWithSingle(Level triple, Level single) const {
		vector<Card> result;

		// 先找三条的牌
		int tripleCount = 0;
		for (Card c : myCards) {
			if (card2level(c) == triple && tripleCount < 3) {
				result.push_back(c);
				tripleCount++;
			}
		}

		// 如果三条不够，返回空
		if (tripleCount < 3) {
			return vector<Card>();
		}

		// 再找单张的牌
		bool foundSingle = false;
		for (Card c : myCards) {
			if (card2level(c) == single && std::find(result.begin(), result.end(), c) == result.end()) {
				result.push_back(c);
				foundSingle = true;
				break;
			}
		}

		// 如果单张找不到，返回空
		if (!foundSingle) {
			return vector<Card>();
		}

		return result;
	}

	vector<Card> findTripleWithPair(Level triple, Level pair) const {
		vector<Card> result;

		// 先找三条的牌
		int tripleCount = 0;
		for (Card c : myCards) {
			if (card2level(c) == triple && tripleCount < 3) {
				result.push_back(c);
				tripleCount++;
			}
		}

		// 如果三条不够，返回空
		if (tripleCount < 3) {
			return vector<Card>();
		}

		// 再找对子的牌
		vector<Card> pairCards;
		for (Card c : myCards) {
			if (card2level(c) == pair && std::find(result.begin(), result.end(), c) == result.end()) {
				pairCards.push_back(c);
				if (pairCards.size() == 2) break;
			}
		}

		// 如果对子不够，返回空
		if (pairCards.size() < 2) {
			return vector<Card>();
		}

		// 将对子加入结果
		result.insert(result.end(), pairCards.begin(), pairCards.end());

		return result;
	}
};

////////////////////////////////////////////////下
int main()
{
	srand(time(nullptr));
	BotzoneIO::read();

	if (stage == Stage::BIDDING)
	{
		//// 做出决策（你只需修改以下部分）
		int handScore = evaluateHandStrength(myCards);
		int bidValue = 0;

		// 判断是否是第一家叫分
		bool isFirstPlayer = bidInput.empty();

		if (isFirstPlayer) {
			// 第一家策略
			if (handScore >= 50) {
				bidValue = 3;
			}
			else if (handScore >= 40) {
				bidValue = 2;
			}
			else if (handScore >= 30) {
				bidValue = 1;
			}
			else {
				bidValue = 0;  // 不叫
			}
		}
		else {
			// 不是第一家，检查前面叫分情况
			int maxPreviousBid = *std::max_element(bidInput.begin(), bidInput.end());

			if (maxPreviousBid > 0 && maxPreviousBid <= 2) {
				// 前面有人叫分且不超过2分
				if (handScore >= 50) {
					bidValue = maxPreviousBid + 1;
				}
				else {
					bidValue = 0;  // 不叫
				}
			}
			else if (maxPreviousBid == 0) {
				// 前面没有人叫分，使用第一家策略
				if (handScore >= 50) {
					bidValue = 3;
				}
				else if (handScore >= 40) {
					bidValue = 2;
				}
				else if (handScore >= 30) {
					bidValue = 1;
				}
				else {
					bidValue = 0;
				}
			}
			else {
				// 前面有人叫3分或者已经不能叫更高，不叫
				bidValue = 0;
			}
		}

		// 确保叫分合法
		if (bidValue > 3) bidValue = 3;
		if (bidValue < 0) bidValue = 0;

		// 输出叫分决策
		BotzoneIO::bid(bidValue);

	}
	else if (stage == Stage::PLAYING)
	{
		// 做出决策（你只需修改以下部分）

		SmartPlayStrategy strategy(myCards, myPosition, landlordPosition,
			cardRemaining, lastValidCombo);
		CardCombo myAction = strategy.makeDecision();

		// 确保是合法牌
		if (myAction.comboType == CardComboType::INVALID) {
			//  fallback: 使用原来的策略
			myAction = lastValidCombo.findFirstValid(myCards.begin(), myCards.end());
		}

		// 决策结束，输出结果

		BotzoneIO::play(myAction.cards.begin(), myAction.cards.end());
	}
}