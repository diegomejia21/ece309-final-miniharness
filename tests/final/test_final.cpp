// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order)
{
	MinHeap<int> h;
	for (int x : {5, 1, 4, 1, 3})
		h.push(x);
	CHECK_EQ(h.size(), std::size_t{5});
	CHECK_EQ(h.top(), 1);
	std::vector<int> got;
	while (!h.empty())
		got.push_back(h.pop());
	CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used)
{
	LruCache<std::string, int> c(2);
	c.put("a", 1);
	c.put("b", 2);
	REQUIRE(c.get("a") != nullptr); // "a" is now the most recent
	c.put("c", 3);					// full: "b" must go
	CHECK(c.contains("a"));
	CHECK(!c.contains("b"));
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
	CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children)
{
	MemoryIndex t;
	for (std::uint64_t id : {50, 30, 70, 60, 80})
		REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
	REQUIRE(t.remove(70));
	std::vector<std::uint64_t> ids;
	t.for_each_in_order([&](const MemoryRecord &r)
						{ ids.push_back(r.id); });
	CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
	CHECK(t.find(70) == nullptr);
	REQUIRE(t.find(80) != nullptr);
	CHECK_EQ(t.find(80)->text, std::string("m80"));
	CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example)
{
	std::vector<ContextItem> items{
		{Role::System, 10, false},	   // 0  protected
		{Role::User, 10, false},	   // 1
		{Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
		{Role::Tool, 10, false},	   // 3  dropped 1st
		{Role::Assistant, 10, false},  // 4
		{Role::Tool, 10, false},	   // 5  dropped 2nd
		{Role::User, 10, false},	   // 6  recent: protected
		{Role::Assistant, 10, false}}; // 7  recent: protected
	ContextPlan p = select_context(items, 50, 2);
	CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
	CHECK_EQ(p.total_tokens, std::size_t{50});
	CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary)
{
	ManualClock clock(100);
	RateLimitPolicy p(2, 10.0, clock); // at most 2 per 10 s
	CommandRequest req;
	req.program = "ls";
	CHECK(p.evaluate(req).kind == Decision::Kind::Allow); // t = 100
	clock.advance(1);
	CHECK(p.evaluate(req).kind == Decision::Kind::Allow); // t = 101
	clock.advance(1);
	CHECK(p.evaluate(req).kind == Decision::Kind::Deny); // t = 102: two in the window
	clock.advance(8);
	CHECK(p.evaluate(req).kind == Decision::Kind::Allow); // t = 110: 100 has left (110 - 100 = 10)
	CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins)
{
	auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
	auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
	PolicyChain chain;
	REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
	REQUIRE(chain.add(std::move(ask1)));
	REQUIRE(chain.add(std::move(ask2)));
	CommandRequest req;
	req.program = "git";
	Decision d = chain.evaluate(req);
	CHECK(d.kind == Decision::Kind::Ask);
	CHECK_EQ(d.policy, std::string("ask1"));

	auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
	auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
	FixedPolicy *after_ptr = after.get(); // still valid: the chain owns it now
	REQUIRE(chain.add(std::move(deny)));
	REQUIRE(chain.add(std::move(after)));
	d = chain.evaluate(req);
	CHECK(d.kind == Decision::Kind::Deny);
	CHECK_EQ(d.policy, std::string("no"));
	CHECK_EQ(after_ptr->calls, 0); // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message)
{
	DepGraph g;
	for (const char *n : {"a", "b", "c", "d"})
		g.add_node(n);
	g.add_edge("a", "b"); // a requires b
	g.add_edge("a", "c");
	g.add_edge("b", "d");
	g.add_edge("c", "d"); // diamond: d is reached twice, but it is not a cycle
	std::vector<std::string> order;
	std::string error;
	REQUIRE(g.order_from("a", &order, &error));
	CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

	g.add_edge("c", "a"); // now a -> c -> a is a cycle
	CHECK(!g.order_from("a", &order, &error));
	CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties)
{
	SkillIndex ix;
	ix.add(0, "format numbers");
	ix.add(1, "csv report with table and numbers");
	ix.add(2, "table format");
	ix.add(3, "unrelated");
	CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
	CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
	REQUIRE(ix.postings("numbers") != nullptr);
	CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// My tests
// =========================================================================

// ---------------- heap ----------------

// top and pop on an empty heap should throw
TEST(heap_empty_throws)
{
	MinHeap<int> h;

	CHECK_THROWS(h.top(), std::out_of_range);
	CHECK_THROWS(h.pop(), std::out_of_range);

	// still works after pushing and popping back to empty
	h.push(7);
	CHECK_EQ(h.pop(), 7);
	CHECK(h.empty());
	CHECK_THROWS(h.pop(), std::out_of_range);
}

// with std::greater the heap acts like a max heap
TEST(heap_greater_makes_max_heap)
{
	MinHeap<int, std::greater<int>> h;
	std::vector<int> got;

	for (int x : {3, 8, 1, 8, 5, 2})
	{
		h.push(x);
	}

	CHECK_EQ(h.top(), 8);

	while (!h.empty())
	{
		got.push_back(h.pop());
	}

	CHECK_EQ(got, (std::vector<int>{8, 8, 5, 3, 2, 1}));
}

// k = 0, k bigger than n, and the example from the spec
TEST(heap_top_k_edge_cases)
{
	std::vector<int> nums{5, 1, 9, 3, 7};
	std::vector<int> none;

	CHECK_EQ(top_k(nums, 2), (std::vector<int>{9, 7}));
	CHECK(top_k(nums, 0).empty());
	CHECK(top_k(none, 3).empty());
	CHECK_EQ(top_k(nums, 10), (std::vector<int>{9, 7, 5, 3, 1}));
	CHECK_EQ(top_k(nums, 5), (std::vector<int>{9, 7, 5, 3, 1}));
}

// top_k agrees with a full sort on random data, and print the times
TEST(heap_top_k_matches_sort_and_timing)
{
	std::mt19937 gen(309);
	std::uniform_int_distribution<int> dist(0, 1000000);
	std::vector<int> nums;
	std::vector<int> sorted;
	std::vector<int> best;

	for (int i = 0; i < 100000; i++)
	{
		nums.push_back(dist(gen));
	}

	// time top_k with k = 10
	auto start = std::chrono::steady_clock::now();
	best = top_k(nums, 10);
	auto end = std::chrono::steady_clock::now();
	double heapMs = std::chrono::duration<double, std::milli>(end - start).count();

	// time a full sort of the same numbers
	sorted = nums;
	start = std::chrono::steady_clock::now();
	std::sort(sorted.begin(), sorted.end(), std::greater<int>());
	end = std::chrono::steady_clock::now();
	double sortMs = std::chrono::duration<double, std::milli>(end - start).count();

	// first 10 of the sorted list should be the same as top_k
	sorted.resize(10);
	CHECK_EQ(best, sorted);

	std::cout << std::fixed << std::setprecision(3);
	std::cout << "    [timing] n = 100000: top_k(k=10) " << heapMs << " ms, std::sort " << sortMs << " ms\n";
}

// ---------------- lru ----------------

// get moves a key to the front, put on an existing key updates it without evicting
TEST(lru_get_refreshes_and_put_updates)
{
	LruCache<std::string, int> c(3);

	c.put("a", 1);
	c.put("b", 2);
	c.put("c", 3);
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "b", "a"}));

	// get on the tail moves it to the front
	REQUIRE(c.get("a") != nullptr);
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a", "c", "b"}));

	// update b, it moves to the front and nothing gets evicted
	c.put("b", 20);
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"b", "a", "c"}));
	CHECK_EQ(c.size(), std::size_t{3});
	REQUIRE(c.get("b") != nullptr);
	CHECK_EQ(*c.get("b"), 20);

	// a miss
	CHECK(c.get("zzz") == nullptr);

	// contains does not change the order or the stats
	CHECK(c.contains("c"));
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"b", "a", "c"}));

	// hits: a, b, b   misses: zzz   evictions: none
	CHECK_EQ(c.stats().hits, std::size_t{3});
	CHECK_EQ(c.stats().misses, std::size_t{1});
	CHECK_EQ(c.stats().evictions, std::size_t{0});

	// one more key pushes out the tail (c)
	c.put("d", 4);
	CHECK(!c.contains("c"));
	CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// capacity 0 never stores, capacity 1 always holds the newest
TEST(lru_capacity_zero_and_one)
{
	LruCache<int, int> zero(0);
	LruCache<int, int> one(1);

	zero.put(1, 10);
	CHECK_EQ(zero.size(), std::size_t{0});
	CHECK(zero.get(1) == nullptr);
	CHECK_EQ(zero.stats().misses, std::size_t{1});
	CHECK_EQ(zero.stats().evictions, std::size_t{0});

	one.put(1, 10);
	one.put(2, 20);
	CHECK(!one.contains(1));
	CHECK(one.contains(2));
	CHECK_EQ(one.size(), std::size_t{1});
	CHECK_EQ(one.stats().evictions, std::size_t{1});

	// updating the only key is not an eviction
	one.put(2, 200);
	REQUIRE(one.get(2) != nullptr);
	CHECK_EQ(*one.get(2), 200);
	CHECK_EQ(one.stats().evictions, std::size_t{1});
}

// erase the head, a middle node, and the tail, check the order each time
TEST(lru_erase_head_middle_tail)
{
	LruCache<std::string, int> c(5);

	for (const char *k : {"a", "b", "c", "d", "e"})
	{
		c.put(k, 0);
	}
	// order is e d c b a

	CHECK(c.erase("e")); // head
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "c", "b", "a"}));

	CHECK(c.erase("c")); // middle
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b", "a"}));

	CHECK(c.erase("a")); // tail
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b"}));

	CHECK(!c.erase("a")); // already gone
	CHECK_EQ(c.size(), std::size_t{2});
	CHECK_EQ(c.stats().evictions, std::size_t{0});

	// tail is still right after erasing, so the next eviction takes b
	c.put("x", 1);
	c.put("y", 1);
	c.put("z", 1);
	c.put("w", 1);
	CHECK(!c.contains("b"));

	// erase down to empty then use it again
	c.clear();
	CHECK_EQ(c.size(), std::size_t{0});
	CHECK(c.keys_mru_to_lru().empty());
	c.put("q", 1);
	CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"q"}));
}

// ---------------- bst ----------------

// helper that gets the ids in order
static std::vector<std::uint64_t> inOrderIds(const MemoryIndex &t)
{
	std::vector<std::uint64_t> ids;
	t.for_each_in_order([&](const MemoryRecord &r)
						{ ids.push_back(r.id); });
	return ids;
}

// leaf, one child, and removing the root down to an empty tree
TEST(bst_remove_leaf_one_child_and_root)
{
	MemoryIndex t;

	// tree looks like this
	//          50
	//        /    \      root
	//      30      70
	//     /  \    /  \   level 2
	//   20   40  60   80
	for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80})
	{
		REQUIRE(t.insert(MemoryRecord{id, "m"}));
	}

	// leaf
	REQUIRE(t.remove(20));
	CHECK_EQ(inOrderIds(t), (std::vector<std::uint64_t>{30, 40, 50, 60, 70, 80}));

	// 30 now has one child (40)
	REQUIRE(t.remove(30));
	CHECK_EQ(inOrderIds(t), (std::vector<std::uint64_t>{40, 50, 60, 70, 80}));

	// root with two children
	REQUIRE(t.remove(50));
	CHECK_EQ(inOrderIds(t), (std::vector<std::uint64_t>{40, 60, 70, 80}));
	CHECK(t.find(50) == nullptr);

	// id that is not there
	CHECK(!t.remove(999));
	CHECK_EQ(t.size(), std::size_t{4});

	// keep removing the root until it is empty
	for (std::uint64_t id : {60, 70, 40, 80})
	{
		REQUIRE(t.remove(id));
	}
	CHECK_EQ(t.size(), std::size_t{0});
	CHECK_EQ(t.height(), std::size_t{0});
	CHECK(inOrderIds(t).empty());

	// tree still works after being emptied
	REQUIRE(t.insert(MemoryRecord{5, "five"}));
	REQUIRE(t.find(5) != nullptr);
	CHECK_EQ(t.find(5)->text, std::string("five"));
}

// duplicates are rejected and in-order comes out sorted
TEST(bst_duplicate_rejected_in_order_sorted)
{
	MemoryIndex t;

	for (std::uint64_t id : {8, 3, 10, 1, 6, 14, 4, 7, 13})
	{
		REQUIRE(t.insert(MemoryRecord{id, "first"}));
	}

	// same id again does nothing
	CHECK(!t.insert(MemoryRecord{6, "second"}));
	CHECK_EQ(t.size(), std::size_t{9});
	REQUIRE(t.find(6) != nullptr);
	CHECK_EQ(t.find(6)->text, std::string("first"));

	CHECK_EQ(inOrderIds(t), (std::vector<std::uint64_t>{1, 3, 4, 6, 7, 8, 10, 13, 14}));

	t.clear();
	CHECK_EQ(t.size(), std::size_t{0});
	CHECK(t.find(8) == nullptr);
}

// height of shapes drawn by hand
TEST(bst_height_hand_drawn)
{
	MemoryIndex t;
	CHECK_EQ(t.height(), std::size_t{0});

	REQUIRE(t.insert(MemoryRecord{50, ""}));
	CHECK_EQ(t.height(), std::size_t{1});

	//      50
	//     /  \    height 2
	//   30    70
	REQUIRE(t.insert(MemoryRecord{30, ""}));
	REQUIRE(t.insert(MemoryRecord{70, ""}));
	CHECK_EQ(t.height(), std::size_t{2});

	//      50
	//     /  \       height 4
	//   30    70
	//          \     80 goes right of 70
	//           80
	//            \   90 goes right of 80
	//             90
	REQUIRE(t.insert(MemoryRecord{80, ""}));
	REQUIRE(t.insert(MemoryRecord{90, ""}));
	CHECK_EQ(t.height(), std::size_t{4});
}

// ids 1..1000 in order make a linked list, shuffled stays short
TEST(bst_height_sequential_vs_shuffled)
{
	MemoryIndex inOrder;
	MemoryIndex shuffled;
	std::vector<std::uint64_t> ids;
	std::mt19937 gen(309);

	for (std::uint64_t id = 1; id <= 1000; id++)
	{
		REQUIRE(inOrder.insert(MemoryRecord{id, ""}));
		ids.push_back(id);
	}

	std::shuffle(ids.begin(), ids.end(), gen);
	for (std::size_t i = 0; i < ids.size(); i++)
	{
		REQUIRE(shuffled.insert(MemoryRecord{ids[i], ""}));
	}

	CHECK_EQ(inOrder.height(), std::size_t{1000});
	CHECK(shuffled.height() < 40);

	std::cout << "    [height] ids 1..1000 in order: " << inOrder.height()
			  << ", shuffled: " << shuffled.height() << "\n";

	// 5000 sequential ids still work
	MemoryIndex big;
	for (std::uint64_t id = 1; id <= 5000; id++)
	{
		REQUIRE(big.insert(MemoryRecord{id, ""}));
	}
	CHECK_EQ(big.size(), std::size_t{5000});
	REQUIRE(big.find(5000) != nullptr);
	REQUIRE(big.remove(1));
	CHECK_EQ(big.size(), std::size_t{4999});
}

// ---------------- ctx ----------------

// system, pinned, and recent items stay even when over budget
TEST(ctx_protected_items_survive_over_budget)
{
	std::vector<ContextItem> items{
		{Role::System, 30, false},	  // 0  protected
		{Role::Tool, 10, true},		  // 1  pinned
		{Role::Tool, 10, false},	  // 2
		{Role::User, 10, false},	  // 3
		{Role::Assistant, 10, false}, // 4  recent
		{Role::Tool, 10, false}};	  // 5  recent
	ContextPlan p = select_context(items, 40, 2);

	// everything that can be dropped is dropped, still over
	CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 5}));
	CHECK_EQ(p.total_tokens, std::size_t{60});
	CHECK(p.over_budget);
}

// tool results go first, then the oldest, and it stops as soon as it fits
TEST(ctx_tools_first_then_oldest)
{
	std::vector<ContextItem> items{
		{Role::User, 10, false},	  // 0
		{Role::Assistant, 10, false}, // 1  dropped 3rd
		{Role::User, 10, false},	  // 2
		{Role::Tool, 10, false},	  // 3  dropped 1st
		{Role::Assistant, 10, false}, // 4
		{Role::Tool, 10, false},	  // 5  dropped 2nd
		{Role::User, 10, false}};	  // 6  recent
	ContextPlan p = select_context(items, 40, 1);

	CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 2, 4, 6}));
	CHECK_EQ(p.total_tokens, std::size_t{40});
	CHECK(!p.over_budget);
}

// everything fits, and keep_recent bigger than the list does not wrap around
TEST(ctx_everything_fits_and_big_keep_recent)
{
	std::vector<ContextItem> items{
		{Role::User, 5, false},
		{Role::Assistant, 5, false},
		{Role::Tool, 5, false}};
	ContextPlan p = select_context(items, 100, 2);

	CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2}));
	CHECK_EQ(p.total_tokens, std::size_t{15});
	CHECK(!p.over_budget);

	// keep_recent covers all of it so nothing can be dropped
	p = select_context(items, 1, 10);
	CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 2}));
	CHECK(p.over_budget);

	// empty list
	p = select_context(std::vector<ContextItem>(), 10, 4);
	CHECK(p.keep.empty());
	CHECK_EQ(p.total_tokens, std::size_t{0});
	CHECK(!p.over_budget);
}

// ---------------- pol ----------------

// helper to make a request
static CommandRequest makeRequest(const std::string &program, const std::vector<std::string> &args)
{
	CommandRequest req;
	req.program = program;
	req.args = args;
	return req;
}

// allow and deny cases of the allowlist, the patterns, and ask for confirm
TEST(pol_allowlist_patterns_confirm)
{
	AllowlistPolicy allow({"ls", "git"});
	ArgumentPatternPolicy patterns({";", "rm -rf", ""});
	ConfirmPolicy confirm({"git"});
	Decision d;

	d = allow.evaluate(makeRequest("ls", {"-l"}));
	CHECK(d.kind == Decision::Kind::Allow);
	CHECK_EQ(d.policy, std::string("allowlist"));
	CHECK(!d.reason.empty());

	d = allow.evaluate(makeRequest("rm", {"x"}));
	CHECK(d.kind == Decision::Kind::Deny);
	CHECK(!d.reason.empty());

	// close but not an exact match
	CHECK(allow.evaluate(makeRequest("lsx", {})).kind == Decision::Kind::Deny);

	CHECK(patterns.evaluate(makeRequest("cat", {"a;", "b"})).kind == Decision::Kind::Deny);
	CHECK(patterns.evaluate(makeRequest("rm", {"-rf", "/"})).kind == Decision::Kind::Deny);
	d = patterns.evaluate(makeRequest("cat", {"notes.txt"}));
	CHECK(d.kind == Decision::Kind::Allow); // empty pattern is ignored
	CHECK_EQ(d.policy, std::string("patterns"));

	d = confirm.evaluate(makeRequest("git", {"status"}));
	CHECK(d.kind == Decision::Kind::Ask);
	CHECK_EQ(d.policy, std::string("confirm"));
	CHECK(confirm.evaluate(makeRequest("ls", {})).kind == Decision::Kind::Allow);
}

// max 0 denies everything, and the queue never holds more than max
TEST(pol_rate_limit_zero_and_memory)
{
	ManualClock clock(0);
	RateLimitPolicy none(0, 10.0, clock);
	RateLimitPolicy three(3, 10.0, clock);
	CommandRequest req = makeRequest("ls", {});
	int allowed = 0;

	CHECK(none.evaluate(req).kind == Decision::Kind::Deny);
	CHECK_EQ(none.tracked(), std::size_t{0});

	// one request every second for 100 seconds, 3 per 10 s window
	for (int t = 0; t < 100; t++)
	{
		if (three.evaluate(req).kind == Decision::Kind::Allow)
		{
			allowed++;
		}
		CHECK(three.tracked() <= 3u);
		clock.advance(1);
	}

	// allowed at 0,1,2 then 10,11,12 and so on, 3 for every 10 seconds
	CHECK_EQ(allowed, 30);

	// denied ones are not recorded, so after a full window everything is open again
	clock.advance(10);
	CHECK(three.evaluate(req).kind == Decision::Kind::Allow);
	CHECK_EQ(three.tracked(), std::size_t{1});
}

// empty chain denies, all allow gives chain, nested deny keeps the leaf name
TEST(pol_chain_empty_all_allow_and_nested)
{
	PolicyChain empty;
	CommandRequest req = makeRequest("ls", {});
	Decision d;

	d = empty.evaluate(req);
	CHECK(d.kind == Decision::Kind::Deny);
	CHECK_EQ(d.policy, std::string("chain"));

	CHECK(!empty.add(nullptr));
	CHECK_EQ(empty.size(), std::size_t{0});

	PolicyChain allAllow;
	REQUIRE(allAllow.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "a")));
	REQUIRE(allAllow.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "b")));
	d = allAllow.evaluate(req);
	CHECK(d.kind == Decision::Kind::Allow);
	CHECK_EQ(d.policy, std::string("chain"));
	CHECK(!d.reason.empty());

	// chain inside a chain
	auto inner = std::make_unique<PolicyChain>();
	REQUIRE(inner->add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls"})));
	PolicyChain outer;
	REQUIRE(outer.add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "asker")));
	REQUIRE(outer.add(std::move(inner)));
	auto last = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "last");
	FixedPolicy *lastPtr = last.get();
	REQUIRE(outer.add(std::move(last)));

	// rm is denied by the inner allowlist, the name stays allowlist
	d = outer.evaluate(makeRequest("rm", {}));
	CHECK(d.kind == Decision::Kind::Deny);
	CHECK_EQ(d.policy, std::string("allowlist"));
	CHECK_EQ(lastPtr->calls, 0);

	// ls passes the inner chain, so the first ask wins
	d = outer.evaluate(req);
	CHECK(d.kind == Decision::Kind::Ask);
	CHECK_EQ(d.policy, std::string("asker"));
	CHECK_EQ(lastPtr->calls, 1);
}

// the full default chain with the real policies, in the main.cpp order
TEST(pol_default_chain_order)
{
	ManualClock clock(0);
	PolicyChain chain;
	REQUIRE(chain.add(std::make_unique<ArgumentPatternPolicy>(std::vector<std::string>{";", "|", "rm -rf", "sudo"})));
	REQUIRE(chain.add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls", "git", "rm"})));
	REQUIRE(chain.add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"git"})));
	REQUIRE(chain.add(std::make_unique<RateLimitPolicy>(2, 60.0, clock)));

	CHECK_EQ(chain.evaluate(makeRequest("ls", {})).policy, std::string("chain"));
	CHECK_EQ(chain.evaluate(makeRequest("rm", {"-rf", "x"})).policy, std::string("patterns"));
	CHECK_EQ(chain.evaluate(makeRequest("cat", {})).policy, std::string("allowlist"));
	CHECK_EQ(chain.evaluate(makeRequest("git", {"log"})).policy, std::string("confirm"));

	// ls and git used the two slots, the denied ones did not
	CHECK_EQ(chain.evaluate(makeRequest("ls", {})).policy, std::string("ratelimit"));
}

// ---------------- graph ----------------

// chain, self loop, three node cycle, missing, and unknown root
TEST(graph_chain_cycles_missing_unknown)
{
	DepGraph g;
	std::vector<std::string> order;
	std::string error;

	for (const char *n : {"a", "b", "c", "s", "x", "y", "z", "p"})
	{
		CHECK(g.add_node(n));
	}
	CHECK(!g.add_node("a"));
	CHECK_EQ(g.node_count(), std::size_t{8});

	// a > b > c
	CHECK(g.add_edge("a", "b"));
	CHECK(g.add_edge("b", "c"));
	CHECK(!g.add_edge("a", "b"));	 // same edge again
	CHECK(!g.add_edge("nope", "a")); // from is not a node
	REQUIRE(g.order_from("a", &order, &error));
	CHECK_EQ(order, (std::vector<std::string>{"c", "b", "a"}));
	CHECK_EQ(g.requirements("a"), (std::vector<std::string>{"b"}));
	CHECK(g.requirements("nope").empty());

	// self loop
	g.add_edge("s", "s");
	CHECK(!g.order_from("s", &order, &error));
	CHECK_EQ(error, std::string("cycle: s -> s"));

	// three node cycle
	g.add_edge("x", "y");
	g.add_edge("y", "z");
	g.add_edge("z", "x");
	CHECK(!g.order_from("x", &order, &error));
	CHECK_EQ(error, std::string("cycle: x -> y -> z -> x"));

	// cycle that does not go through the root
	CHECK(!g.order_from("z", &order, &error));
	CHECK_EQ(error, std::string("cycle: z -> x -> y -> z"));

	// missing requirement
	CHECK(g.add_edge("p", "gone"));
	CHECK(!g.order_from("p", &order, &error));
	CHECK_EQ(error, std::string("missing: gone (required by p)"));

	CHECK(!g.order_from("ghost", &order, &error));
	CHECK_EQ(error, std::string("unknown: ghost"));
}

// diamond loads each skill once, and dependents are nearest first then by name
TEST(graph_diamond_and_dependents_order)
{
	DepGraph g;
	std::vector<std::string> order;
	std::string error;

	for (const char *n : {"top", "left", "right", "base", "extra", "zeta"})
	{
		g.add_node(n);
	}

	// top needs left and right, both need base, extra needs top, zeta needs base
	g.add_edge("top", "left");
	g.add_edge("top", "right");
	g.add_edge("left", "base");
	g.add_edge("right", "base");
	g.add_edge("extra", "top");
	g.add_edge("zeta", "base");

	REQUIRE(g.order_from("top", &order, &error));
	CHECK_EQ(order, (std::vector<std::string>{"base", "left", "right", "top"}));

	// distance 1: left right zeta, distance 2: top, distance 3: extra
	CHECK_EQ(g.dependents("base"), (std::vector<std::string>{"left", "right", "zeta", "top", "extra"}));
	CHECK(g.dependents("extra").empty());

	// works for a name that is not a node
	g.add_edge("left", "phantom");
	CHECK_EQ(g.dependents("phantom"), (std::vector<std::string>{"left", "top", "extra"}));

	// works with a cycle and does not list the name itself
	g.add_edge("base", "extra");
	CHECK_EQ(g.dependents("base"), (std::vector<std::string>{"left", "right", "zeta", "top", "extra"}));
}

// ---------------- index ----------------

// a word shows up once per document, empty cases return nothing
TEST(index_postings_once_and_empty_cases)
{
	SkillIndex ix;

	ix.add(0, "csv csv CSV report");
	ix.add(1, "report the table");
	ix.add(2, "Table, table, TABLE!");

	REQUIRE(ix.postings("csv") != nullptr);
	CHECK_EQ(*ix.postings("csv"), (std::vector<std::size_t>{0}));
	CHECK_EQ(*ix.postings("table"), (std::vector<std::size_t>{1, 2}));
	CHECK(ix.postings("missing") == nullptr);
	CHECK_EQ(ix.word_count(), std::size_t{4}); // csv report the table

	CHECK(ix.search("", 5).empty());
	CHECK(ix.search("nothing here", 5).empty());
	CHECK(ix.search("table", 0).empty());

	// repeated query word only counts once
	CHECK_EQ(ix.search("table table report", 5), (std::vector<std::size_t>{1, 0, 2}));
}

// index agrees with linear_search and print the time for both
TEST(index_matches_linear_and_timing)
{
	std::mt19937 gen(309);
	std::uniform_int_distribution<int> wordDist(0, 1999);
	std::vector<std::string> queries;

	// make 200 two word queries
	for (int q = 0; q < 200; q++)
	{
		queries.push_back("w" + std::to_string(wordDist(gen)) + " w" + std::to_string(wordDist(gen)));
	}

	std::cout << std::fixed << std::setprecision(4);

	for (int numDocs : {100, 1000, 5000})
	{
		SkillIndex ix;
		std::vector<std::string> docs;

		// each document has 12 random words out of 2000
		for (int d = 0; d < numDocs; d++)
		{
			std::string text;
			for (int w = 0; w < 12; w++)
			{
				text += "w" + std::to_string(wordDist(gen)) + " ";
			}
			docs.push_back(text);
			ix.add(d, text);
		}

		// both should give the same answer
		for (std::size_t q = 0; q < 20; q++)
		{
			CHECK_EQ(ix.search(queries[q], 5), linear_search(docs, queries[q], 5));
		}

		auto start = std::chrono::steady_clock::now();
		for (std::size_t q = 0; q < queries.size(); q++)
		{
			ix.search(queries[q], 5);
		}
		auto end = std::chrono::steady_clock::now();
		double indexMs = std::chrono::duration<double, std::milli>(end - start).count() / queries.size();

		start = std::chrono::steady_clock::now();
		for (std::size_t q = 0; q < queries.size(); q++)
		{
			linear_search(docs, queries[q], 5);
		}
		end = std::chrono::steady_clock::now();
		double linearMs = std::chrono::duration<double, std::milli>(end - start).count() / queries.size();

		std::cout << "    [timing] " << numDocs << " docs: index " << indexMs
				  << " ms/query, linear " << linearMs << " ms/query\n";
	}
}

int main(int argc, char **argv) { return mt::run_all(argc, argv); }
