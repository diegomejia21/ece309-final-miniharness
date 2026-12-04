// src/skills/skill_index.cpp
// inverted index, word -> list of documents that have it

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <utility>
using namespace std;

// functor that says if match a is worse than match b
// lower score is worse, same score then the bigger id is worse
struct WorseMatch
{
	bool operator()(const pair<size_t, size_t> &a, const pair<size_t, size_t> &b) const
	{
		if (a.first != b.first)
		{
			return a.first < b.first;
		}
		return a.second > b.second;
	}
};

void SkillIndex::add(size_t doc_id, string_view text)
{
	vector<string> words = unique_tokens(text); // every word once

	// add the document to the list of every word
	for (size_t i = 0; i < words.size(); i++)
	{
		postings_[words[i]].push_back(doc_id);
	}
}

const vector<size_t> *SkillIndex::postings(string_view word) const
{
	auto it = postings_.find(string(word)); // iterator to look for the word

	// no document has this word
	if (it == postings_.end())
	{
		return nullptr;
	}

	return &it->second;
}

size_t SkillIndex::word_count() const noexcept
{
	return postings_.size();
}

vector<size_t> SkillIndex::search(string_view query, size_t k) const
{
	vector<size_t> result;				  // holds the best doc ids
	vector<string> words;				  // words of the query, each once
	unordered_map<size_t, size_t> score;  // doc id -> number of query words it has
	vector<pair<size_t, size_t>> matches; // score, doc id of every match
	vector<pair<size_t, size_t>> best;	  // the k best matches

	if (k == 0)
	{
		return result;
	}

	words = unique_tokens(query);

	// only look at the lists of the query words
	for (size_t i = 0; i < words.size(); i++)
	{
		auto it = postings_.find(words[i]);

		// no document has this word
		if (it == postings_.end())
		{
			continue;
		}

		// give a point to every document in the list
		for (size_t j = 0; j < it->second.size(); j++)
		{
			score[it->second[j]]++;
		}
	}

	for (auto it = score.begin(); it != score.end(); it++)
	{
		matches.push_back(make_pair(it->second, it->first));
	}

	// keep the k best with the heap
	best = top_k(matches, k, WorseMatch());

	for (size_t i = 0; i < best.size(); i++)
	{
		result.push_back(best[i].second);
	}

	return result;
}
