/*
    test_prefix.cpp : unit tests of the prefix tree (PrefixTree), the
    structure that decides which consumers receive a message according to the key
    prefix they subscribed with.

    Each test = what("what it checks") + one or several CHECK("scenario", expected, got).
    The layout of the output is done by test_main.cpp / test_report.hpp.
*/

#include <algorithm>
#include <string>
#include <vector>

#include "prefix_tree.hpp"
#include "test_report.hpp"

// match() does not promise an order between consumers: sort before comparing.
static Names sorted(Names v) {
	std::sort(v.begin(), v.end());
	return v;
}

// Titles shown in the output, one per group of tests.
static SectionTitle t1("PrefixMatching", "Basic prefix matching (exact, partial, no match)");
static SectionTitle t2("EmptyPrefix", "Empty prefix: receives every message");
static SectionTitle t3("Consumers", "Several consumers and nested prefixes");
static SectionTitle t4("Operations", "Data structure operations (insert, remove, memory cleanup)");
static SectionTitle t5("EdgeCases", "Edge cases (empty tree, binary keys, long prefix)");
static SectionTitle t6("LargeScale", "Large scale (thousands of prefixes and consumers)");
static SectionTitle t7("Integration", "Integration: the tree against a naive filter");

// ===========================================================================
// 1. Basic prefix matching
// ===========================================================================

TEST(PrefixMatching, ExactMatch) {
	what("a consumer whose prefix is identical to the key receives the message");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("prefix \"user\", key \"user\": who receives it?", Names({"c1"}), t.match("user"));
}

TEST(PrefixMatching, PrefixMatch) {
	what("a consumer whose prefix is the beginning of a longer key receives the message");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("prefix \"user\", key \"user.login\": who receives it?", Names({"c1"}), t.match("user.login"));
}

TEST(PrefixMatching, NoMatch) {
	what("a consumer whose prefix is not the beginning of the key receives nothing");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("prefix \"user\", key \"admin\": who receives it?", Names(), t.match("admin"));
}

TEST(PrefixMatching, KeyShorterThanPrefixDoesNotMatch) {
	what("a key shorter than the prefix does not match (the prefix is not fully contained in the key)");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("prefix \"user\", key \"us\": who receives it?", Names(), t.match("us"));
	CHECK("prefix \"user\", key \"u\": who receives it?", Names(), t.match("u"));
}

TEST(PrefixMatching, PrefixMustBeAtTheBeginning) {
	what("the prefix must match the START of the key, not a part in the middle");
	PrefixTree t;
	t.insert("create", "c1");
	CHECK("prefix \"create\", key \"user.create\": who receives it?", Names(), t.match("user.create"));
}

TEST(PrefixMatching, CaseSensitive) {
	what("matching is case sensitive");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("prefix \"user\", key \"User\": who receives it?", Names(), t.match("User"));
}

TEST(PrefixMatching, SubjectExample) {
	what("the example of the subject: consumer client0 with prefix user.create, messages user.create / user.update / user.delete");
	PrefixTree t;
	t.insert("user.create", "client0");
	CHECK("key \"user.create\": who receives it?", Names({"client0"}), t.match("user.create"));
	CHECK("key \"user.update\": who receives it?", Names(), t.match("user.update"));
	CHECK("key \"user.delete\": who receives it?", Names(), t.match("user.delete"));
}

// ===========================================================================
// 2. Empty prefix (wildcard)
// ===========================================================================

TEST(EmptyPrefix, ReceivesEverything) {
	what("a consumer with an empty prefix receives every message, whatever the key");
	PrefixTree t;
	t.insert("", "all");
	CHECK("empty prefix, key \"user\"", Names({"all"}), t.match("user"));
	CHECK("empty prefix, key \"admin.x\"", Names({"all"}), t.match("admin.x"));
	CHECK("empty prefix, empty key", Names({"all"}), t.match(""));
}

TEST(EmptyPrefix, DoesNotCreateNodes) {
	what("empty-prefix consumers are NOT stored in the tree (the subject asks to add them directly to the delivery list)");
	PrefixTree t;
	t.insert("", "all");
	CHECK("number of nodes in the tree after inserting an empty prefix (root only)", 1u, t.nodeCount());
}

TEST(EmptyPrefix, MixedWithOtherPrefixes) {
	what("an empty-prefix consumer and a normal one in the same tree");
	PrefixTree t;
	t.insert("", "all");
	t.insert("user", "u");
	CHECK("key \"user.x\": both the wildcard and \"user\" consumers receive it", Names({"all", "u"}), sorted(t.match("user.x")));
	CHECK("key \"admin\": only the wildcard consumer receives it", Names({"all"}), t.match("admin"));
}

TEST(EmptyPrefix, EmptyKeyOnlyMatchesWildcard) {
	what("a message with an empty key only reaches the empty-prefix consumers");
	PrefixTree t;
	t.insert("", "all");
	t.insert("a", "a");
	CHECK("empty key: who receives it?", Names({"all"}), t.match(""));
}

// ===========================================================================
// 3. Several consumers and nested prefixes
// ===========================================================================

TEST(Consumers, SeveralConsumersSamePrefix) {
	what("several consumers can share the same prefix and all receive the message");
	PrefixTree t;
	t.insert("user", "c1");
	t.insert("user", "c2");
	t.insert("user", "c3");
	CHECK("3 consumers on \"user\", key \"user.x\": who receives it?", Names({"c1", "c2", "c3"}), sorted(t.match("user.x")));
}

TEST(Consumers, NestedPrefixesAllMatch) {
	what("when prefixes are nested (user, user.create), every one that starts the key matches");
	PrefixTree t;
	t.insert("user", "short");
	t.insert("user.create", "long");
	t.insert("admin", "other");
	CHECK("key \"user.create\": both \"user\" and \"user.create\" consumers", Names({"long", "short"}), sorted(t.match("user.create")));
	CHECK("key \"user.update\": only the \"user\" consumer", Names({"short"}), t.match("user.update"));
	CHECK("key \"admin\": only the \"admin\" consumer", Names({"other"}), t.match("admin"));
}

TEST(Consumers, OrderIsWildcardThenShortToLong) {
	what("order of the result: empty prefixes first, then shorter prefixes before longer ones");
	PrefixTree t;
	t.insert("user.create", "long");
	t.insert("user", "short");
	t.insert("", "all");
	CHECK("key \"user.create\": consumers in order", Names({"all", "short", "long"}), t.match("user.create"));
}

// ===========================================================================
// 4. Data structure operations
// ===========================================================================

TEST(Operations, InsertDuplicateIsRefused) {
	what("registering the same consumer twice on the same prefix is refused and does not duplicate delivery");
	PrefixTree t;
	CHECK("first insert (\"user\", c1) returns", true, t.insert("user", "c1"));
	CHECK("second identical insert returns", false, t.insert("user", "c1"));
	CHECK("number of registrations", 1u, t.size());
	CHECK("key \"user\": c1 receives the message only once", Names({"c1"}), t.match("user"));
}

TEST(Operations, DuplicateWildcardIsRefused) {
	what("same rule for the empty prefix");
	PrefixTree t;
	CHECK("first insert (\"\", c1) returns", true, t.insert("", "c1"));
	CHECK("second identical insert returns", false, t.insert("", "c1"));
	CHECK("number of registrations", 1u, t.size());
}

TEST(Operations, SameConsumerOnTwoPrefixesIsAllowed) {
	what("the same consumer name can be registered on two different prefixes");
	PrefixTree t;
	CHECK("insert (\"a\", c1) returns", true, t.insert("a", "c1"));
	CHECK("insert (\"b\", c1) returns", true, t.insert("b", "c1"));
	CHECK("number of registrations", 2u, t.size());
}

TEST(Operations, RemoveStopsDelivery) {
	what("a removed consumer no longer receives messages, the others still do");
	PrefixTree t;
	t.insert("user", "c1");
	t.insert("user", "c2");
	CHECK("remove (\"user\", c1) returns", true, t.remove("user", "c1"));
	CHECK("key \"user\": who receives it after the removal?", Names({"c2"}), t.match("user"));
	CHECK("number of registrations", 1u, t.size());
}

TEST(Operations, RemoveUnknownReturnsFalse) {
	what("removing something that was never registered returns false and changes nothing");
	PrefixTree t;
	t.insert("user", "c1");
	CHECK("remove right prefix, unknown consumer", false, t.remove("user", "nobody"));
	CHECK("remove unknown prefix \"admin\"", false, t.remove("admin", "c1"));
	CHECK("remove \"user.create\" (path goes beyond the registered prefix)", false, t.remove("user.create", "c1"));
	CHECK("remove \"us\" (node exists but holds no consumer)", false, t.remove("us", "c1"));
	CHECK("remove empty prefix (c1 is not a wildcard consumer)", false, t.remove("", "c1"));
	CHECK("number of registrations is unchanged", 1u, t.size());
}

TEST(Operations, RemoveWildcard) {
	what("an empty-prefix consumer can be removed");
	PrefixTree t;
	t.insert("", "all");
	CHECK("remove (\"\", all) returns", true, t.remove("", "all"));
	CHECK("key \"anything\": who receives it?", Names(), t.match("anything"));
	CHECK("number of registrations", 0u, t.size());
}

TEST(Operations, RemoveFreesUselessNodes) {
	what("after the last consumer of a branch is removed, the branch is freed (no memory kept for nothing)");
	PrefixTree t;
	t.insert("user.create", "c1");
	CHECK("nodes after inserting \"user.create\" (root + 11 letters)", 12u, t.nodeCount());
	CHECK("remove (\"user.create\", c1) returns", true, t.remove("user.create", "c1"));
	CHECK("nodes after the removal (root only)", 1u, t.nodeCount());
}

TEST(Operations, RemoveKeepsNodesStillUsed) {
	what("removing a long prefix must not free the nodes still needed by a shorter prefix");
	PrefixTree t;
	t.insert("user", "short");
	t.insert("user.create", "long");
	CHECK("remove (\"user.create\", long) returns", true, t.remove("user.create", "long"));
	CHECK("nodes left (root + \"user\" = 5, still used by \"short\")", 5u, t.nodeCount());
	CHECK("key \"user.create\": the shorter prefix still matches", Names({"short"}), t.match("user.create"));
	CHECK("remove (\"user\", short) returns", true, t.remove("user", "short"));
	CHECK("nodes left after removing the last consumer (root only)", 1u, t.nodeCount());
}

TEST(Operations, RemoveKeepsSiblingBranch) {
	what("removing a consumer must not damage a neighbour branch that shares the beginning of the path");
	PrefixTree t;
	t.insert("user.create", "a");
	t.insert("user.update", "b");
	CHECK("remove (\"user.create\", a) returns", true, t.remove("user.create", "a"));
	CHECK("key \"user.update\": b still receives it", Names({"b"}), t.match("user.update"));
}

TEST(Operations, ReinsertAfterRemove) {
	what("a consumer can register again after having been removed");
	PrefixTree t;
	t.insert("user", "c1");
	t.remove("user", "c1");
	CHECK("insert (\"user\", c1) again returns", true, t.insert("user", "c1"));
	CHECK("key \"user\": who receives it?", Names({"c1"}), t.match("user"));
}

TEST(Operations, ChangePrefixOfAConsumer) {
	what("a returning subscriber with a new --prefix: remove the old prefix, insert the new one");
	PrefixTree t;
	t.insert("user", "c1");
	t.remove("user", "c1");
	t.insert("admin", "c1");
	CHECK("key \"user\" (old prefix): who receives it?", Names(), t.match("user"));
	CHECK("key \"admin\" (new prefix): who receives it?", Names({"c1"}), t.match("admin"));
}

// ===========================================================================
// 5. Edge cases
// ===========================================================================

TEST(EdgeCases, EmptyTrie) {
	what("an empty tree: no match, no crash, nothing to remove");
	PrefixTree t;
	CHECK("key \"anything\" on an empty tree", Names(), t.match("anything"));
	CHECK("empty key on an empty tree", Names(), t.match(""));
	CHECK("number of registrations", 0u, t.size());
	CHECK("number of nodes (root only)", 1u, t.nodeCount());
	CHECK("remove on an empty tree returns", false, t.remove("user", "c1"));
}

TEST(EdgeCases, SingleCharacterPrefix) {
	what("the smallest non-empty prefix: one character");
	PrefixTree t;
	t.insert("a", "c1");
	CHECK("prefix \"a\", key \"a\"", Names({"c1"}), t.match("a"));
	CHECK("prefix \"a\", key \"abc\"", Names({"c1"}), t.match("abc"));
	CHECK("prefix \"a\", key \"b\"", Names(), t.match("b"));
}

TEST(EdgeCases, KeysWithSpecialCharacters) {
	what("keys with ':' and with bytes >= 128 (a signed char would be negative and break the array index)");
	PrefixTree t;
	t.insert("a:b", "c1");
	t.insert("\xff\xfe", "high");
	CHECK("prefix \"a:b\", key \"a:b:c\"", Names({"c1"}), t.match("a:b:c"));
	CHECK("prefix \"\\xff\\xfe\", key \"\\xff\\xfe\\x01\"", Names({"high"}), t.match("\xff\xfe\x01"));
}

TEST(EdgeCases, BinaryKeyWithNulByte) {
	what("binary keys (--raw) may contain a '\\0' byte: it must be treated like any other byte");
	PrefixTree t;
	t.insert(std::string("ab\0cd", 5), "bin");
	CHECK("prefix \"ab\\x00cd\", key \"ab\\x00cd\\x00x\"", Names({"bin"}), t.match(std::string("ab\0cd\0x", 7)));
	CHECK("prefix \"ab\\x00cd\", key \"ab\" (stops before the NUL)", Names(), t.match("ab"));
	CHECK("prefix \"ab\\x00cd\", key \"ab\\x00ce\" (last byte differs)", Names(), t.match(std::string("ab\0ce", 5)));
}

TEST(EdgeCases, LongPrefix) {
	what("a prefix of 1024 bytes (the maximum size of a key + value in the subject)");
	PrefixTree t;
	std::string p(1024, 'x');
	t.insert(p, "c1");
	CHECK("key = the prefix followed by \"tail\": who receives it?", Names({"c1"}), t.match(p + "tail"));
	CHECK("key = the prefix minus its last byte: who receives it?", Names(), t.match(p.substr(0, 1023)));
	CHECK("remove the 1024-byte prefix returns", true, t.remove(p, "c1"));
	CHECK("nodes after the removal (root only)", 1u, t.nodeCount());
}

// ===========================================================================
// 6. Large scale
// ===========================================================================

TEST(LargeScale, ManyPrefixes) {
	what("5000 different prefixes (p0 ... p4999), one consumer each");
	PrefixTree t;
	bool allInserted = true;
	for (int i = 0; i < 5000; i++) {
		allInserted = allInserted && t.insert("p" + std::to_string(i), "c" + std::to_string(i));
	}
	CHECK("all 5000 insertions succeeded", true, allInserted);
	CHECK("number of registrations", 5000u, t.size());
	CHECK("key \"p42\": prefixes \"p4\" and \"p42\" match", Names({"c4", "c42"}), sorted(t.match("p42")));
	CHECK("key \"p4999x\": prefixes \"p4\", \"p49\", \"p499\", \"p4999\" match",
	      Names({"c4", "c49", "c499", "c4999"}), sorted(t.match("p4999x")));
	CHECK("key \"q1\": no prefix starts with q", Names(), t.match("q1"));
	bool allRemoved = true;
	for (int i = 0; i < 5000; i++) {
		allRemoved = allRemoved && t.remove("p" + std::to_string(i), "c" + std::to_string(i));
	}
	CHECK("all 5000 removals succeeded", true, allRemoved);
	CHECK("number of registrations after removing everything", 0u, t.size());
	CHECK("nodes after removing everything (root only)", 1u, t.nodeCount());
}

TEST(LargeScale, ManyConsumersOnOnePrefix) {
	what("2000 consumers on the same prefix: a message must reach all of them");
	PrefixTree t;
	for (int i = 0; i < 2000; i++) {
		t.insert("topic", "c" + std::to_string(i));
	}
	CHECK("key \"topic.x\": number of consumers that receive it", 2000u, t.match("topic.x").size());
}

// ===========================================================================
// 7. Integration: the tree against a naive reference
// ===========================================================================

// Naive but obviously correct filter: test every registration one by one.
static Names naiveMatch(const std::vector<std::pair<std::string, std::string> >& regs, const std::string& key) {
	Names result;
	for (std::size_t i = 0; i < regs.size(); i++) {
		const std::string& prefix = regs[i].first;
		if (prefix.size() <= key.size() && key.compare(0, prefix.size(), prefix) == 0) {
			result.push_back(regs[i].second);
		}
	}
	return result;
}

// Small deterministic pseudo-random generator, so the test always gives the same result.
static unsigned int nextRand(unsigned int& state) {
	state = state * 1103515245u + 12345u;
	return (state >> 16) & 0x7fff;
}

static std::string randomString(unsigned int& state, unsigned int maxLen) {
	std::string s;
	unsigned int len = nextRand(state) % (maxLen + 1);
	for (unsigned int i = 0; i < len; i++) {
		s += static_cast<char>('a' + nextRand(state) % 3);   // tiny alphabet: many shared prefixes
	}
	return s;
}

TEST(Integration, MixedPrefixesAgainstNaiveFilter) {
	what("complete filtering with mixed prefixes (empty, short, long, nested): the tree must give the same answer as a naive filter that tests every prefix one by one");
	unsigned int state = 12345;
	PrefixTree t;
	std::vector<std::pair<std::string, std::string> > regs;

	bool allInserted = true;
	for (int i = 0; i < 300; i++) {
		std::string prefix = randomString(state, 6);   // may be empty
		std::string consumer = "c" + std::to_string(i);
		allInserted = allInserted && t.insert(prefix, consumer);
		regs.push_back(std::make_pair(prefix, consumer));
	}
	CHECK("300 consumers inserted with pseudo-random prefixes (letters a,b,c; length 0 to 6)", true, allInserted);

	bool allRemoved = true;
	std::vector<std::pair<std::string, std::string> > left;
	for (std::size_t i = 0; i < regs.size(); i++) {
		if (i % 3 == 0) {
			allRemoved = allRemoved && t.remove(regs[i].first, regs[i].second);
		} else {
			left.push_back(regs[i]);
		}
	}
	CHECK("one consumer out of three removed", true, allRemoved);
	CHECK("registrations left", left.size(), t.size());

	int different = 0;
	std::string firstBadKey;
	for (int i = 0; i < 2000; i++) {
		std::string key = randomString(state, 10);
		if (sorted(t.match(key)) != sorted(naiveMatch(left, key))) {
			if (different == 0) {
				firstBadKey = key;
			}
			different++;
		}
	}
	CHECK("2000 random keys: number of keys where the tree and the naive filter disagree", 0, different);
	if (different > 0) {
		std::cout << "        first key where they disagree: " << fmt(firstBadKey) << std::endl;
	}
}
