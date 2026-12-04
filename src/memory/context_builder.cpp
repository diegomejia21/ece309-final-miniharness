// src/memory/context_builder.cpp
// picks which messages fit in the token budget

#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>
using namespace std;

ContextPlan select_context(const vector<ContextItem> &items, size_t budget, size_t keep_recent)
{
	ContextPlan plan;					   // holds the result
	vector<bool> keep(items.size(), true); // marks which items are still kept
	MinHeap<pair<int, size_t>> dropHeap;   // heap of lowest rank and oldest on top
	pair<int, size_t> nextDrop;			   // next item to drop
	size_t totalTokens = 0;				   // tokens of the kept items
	size_t firstRecent;					   // index where the recent items start

	// add up the tokens of every item
	for (size_t i = 0; i < items.size(); i++)
	{
		totalTokens += items[i].tokens;
	}

	// find where the recent items start
	if (keep_recent >= items.size())
	{
		firstRecent = 0;
	}
	else
	{
		firstRecent = items.size() - keep_recent;
	}

	// too many tokens
	if (totalTokens > budget)
	{
		// only items that are not protected
		for (size_t i = 0; i < items.size(); i++)
		{
			if (items[i].role != Role::System && !items[i].pinned && i < firstRecent)
			{
				dropHeap.push(make_pair(drop_rank(items[i].role), i));
			}
		}

		// drop items until it fits
		while (totalTokens > budget && !dropHeap.empty())
		{
			nextDrop = dropHeap.pop();
			keep[nextDrop.second] = false;
			totalTokens -= items[nextDrop.second].tokens;
		}
	}

	// collect the kept indices in order
	for (size_t i = 0; i < items.size(); i++)
	{
		if (keep[i])
		{
			plan.keep.push_back(i);
		}
	}

	plan.total_tokens = totalTokens;
	plan.over_budget = totalTokens > budget;

	return plan;
}
