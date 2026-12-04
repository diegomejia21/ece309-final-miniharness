// src/skills/dep_graph.cpp
// directed graph of skills, dfs for the load order and bfs for dependents

#include "skills/dep_graph.h"

#include <algorithm>
#include <queue>
#include <unordered_set>
using namespace std;

// colors for the dfs
const int WHITE = 0; // not visited yet
const int GRAY = 1;	 // on the current path
const int BLACK = 2; // finished

bool DepGraph::add_node(const string &name)
{
	// node is already in the graph
	if (requires_.find(name) != requires_.end())
	{
		return false;
	}

	// new node starts with no requirements
	requires_[name] = vector<string>();

	return true;
}

bool DepGraph::add_edge(const string &from, const string &to)
{
	auto it = requires_.find(from); // iterator to look for the from node

	// from is not a node
	if (it == requires_.end())
	{
		return false;
	}

	// edge is already there
	for (size_t i = 0; i < it->second.size(); i++)
	{
		if (it->second[i] == to)
		{
			return false;
		}
	}

	// add the edge both ways, normal for dfs and reversed for bfs
	it->second.push_back(to);
	required_by_[to].push_back(from);

	return true;
}

bool DepGraph::has_node(const string &name) const
{
	return requires_.find(name) != requires_.end();
}

size_t DepGraph::node_count() const noexcept
{
	return requires_.size();
}

const vector<string> &DepGraph::requirements(const string &name) const
{
	static const vector<string> kNone; // empty list for unknown names
	auto it = requires_.find(name);	   // iterator to look for the node

	if (it == requires_.end())
	{
		return kNone;
	}

	return it->second;
}

bool DepGraph::order_from(const string &root, vector<string> *out, string *error) const
{
	unordered_map<string, int> color; // color of every node visited, missing means white
	vector<string> path;			  // nodes on the current dfs path

	// root is not in the graph
	if (!has_node(root))
	{
		*error = "unknown: " + root;
		return false;
	}

	out->clear();

	return dfs(root, color, path, out, error);
}

bool DepGraph::dfs(const string &node, unordered_map<string, int> &color,
				   vector<string> &path, vector<string> *out, string *error) const
{
	const vector<string> &reqs = requirements(node); // requirements of this node
	int nextColor;									 // color of the next node
	size_t cycleStart;								 // where the cycle starts on the path
	string cycle;									 // cycle message

	// node is now on the current path
	color[node] = GRAY;
	path.push_back(node);

	for (size_t i = 0; i < reqs.size(); i++)
	{
		const string &next = reqs[i];

		// requirement is not a skill
		if (!has_node(next))
		{
			*error = "missing: " + next + " (required by " + node + ")";
			return false;
		}

		// get the color of the next node
		nextColor = WHITE;
		if (color.find(next) != color.end())
		{
			nextColor = color[next];
		}

		// next node is still on the path so this is a cycle
		if (nextColor == GRAY)
		{
			// find where the next node is on the path
			cycleStart = 0;
			while (path[cycleStart] != next)
			{
				cycleStart++;
			}

			// message from there to the end
			cycle = "cycle: ";
			for (size_t j = cycleStart; j < path.size(); j++)
			{
				cycle += path[j] + " -> ";
			}
			cycle += next;

			*error = cycle;
			return false;
		}
		// not visited yet, so visit it
		else if (nextColor == WHITE)
		{
			if (!dfs(next, color, path, out, error))
			{
				return false;
			}
		}
		// black means it is already finished
	}

	// node is finished
	color[node] = BLACK;
	path.pop_back();
	out->push_back(node);

	return true;
}

vector<string> DepGraph::dependents(const string &name) const
{
	vector<string> result;			  // every dependent, nearest first
	vector<string> level;			  // nodes found at the current distance
	unordered_set<string> discovered; // nodes already found
	queue<string> frontier;			  // nodes waiting to be visited
	size_t levelSize;				  // how many nodes are at this distance
	string node;					  // node being visited

	discovered.insert(name);
	frontier.push(name);

	while (!frontier.empty())
	{
		levelSize = frontier.size();
		level.clear();

		// visit every node at this distance
		for (size_t i = 0; i < levelSize; i++)
		{
			node = frontier.front();
			frontier.pop();

			auto it = required_by_.find(node); // iterator to the nodes that need this one

			// nothing needs this node
			if (it == required_by_.end())
			{
				continue;
			}

			// add the ones not found yet
			for (size_t j = 0; j < it->second.size(); j++)
			{
				if (discovered.find(it->second[j]) == discovered.end())
				{
					discovered.insert(it->second[j]);
					level.push_back(it->second[j]);
				}
			}
		}

		// same distance goes in alphabetical order
		sort(level.begin(), level.end());

		for (size_t i = 0; i < level.size(); i++)
		{
			result.push_back(level[i]);
			frontier.push(level[i]);
		}
	}

	return result;
}
