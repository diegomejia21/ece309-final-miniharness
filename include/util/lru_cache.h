// include/util/lru_cache.h
// A fixed-capacity cache that evicts the Least Recently Used entry.
// Both get() and put() are O(1) (expected)

#pragma once
#include <cstddef>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename Key, typename Value, typename Hash = std::hash<Key>>
class LruCache
{
public:
	struct Stats
	{
		std::size_t hits = 0;	   // found the key
		std::size_t misses = 0;	   // did not find the key
		std::size_t evictions = 0; // removed the LRU entry to make room
	};

	// A cache holding at most capacity entries. Capacity 0 never stores anything.
	explicit LruCache(std::size_t capacity) : capacity_(capacity) {}

	// Frees every node.
	~LruCache() { clear(); }

	LruCache(const LruCache &) = delete;
	LruCache &operator=(const LruCache &) = delete;

	// Hit: moves the entry to the front, counts a hit, returns a pointer to the value.
	// Miss: counts a miss and returns nullptr.
	const Value *get(const Key &key)
	{
		// iterator to look for the key
		auto it = map_.find(key);
		Node *node; // variable to hold the node that was found

		// key is not in the cache
		if (it == map_.end())
		{
			stats_.misses++;
			return nullptr;
		}

		// key was found, move it to the front
		node = it->second;
		unlinkNode(node);
		pushFront(node);
		stats_.hits++;

		return &node->value;
	}

	// present, replaces the value and moves it to the front
	// absent, evicts the tail if full, then adds the new entry at the front
	void put(const Key &key, Value value)
	{
		auto it = map_.find(key); // look for the key
		Node *node;				  // variable for node being updated or added
		Node *victim;			  // variable to hold the node that gets evicted

		// a cache with no room never stores anything
		if (capacity_ == 0)
		{
			return;
		}

		// key is already in the cache, update it and move it to the front
		if (it != map_.end())
		{
			node = it->second;
			node->value = std::move(value);
			unlinkNode(node);
			pushFront(node);
			return;
		}

		// cache is full, remove the least recently used node at the tail
		if (map_.size() >= capacity_)
		{
			victim = tail_;
			unlinkNode(victim);
			map_.erase(victim->key); // erase the key before deleting the node
			delete victim;
			stats_.evictions++;
		}

		// add the new node at the front
		node = new Node{key, std::move(value), nullptr, nullptr};
		pushFront(node);
		map_[key] = node;
	}

	// True if the key is cached.
	bool contains(const Key &key) const
	{
		return map_.find(key) != map_.end();
	}

	// Removes the key if present not an eviction, returns whether it was.
	bool erase(const Key &key)
	{
		auto it = map_.find(key); // look for the key
		Node *node;				  // variable to hold the node being removed

		// key is not in the cache
		if (it == map_.end())
		{
			return false;
		}

		node = it->second;
		unlinkNode(node);
		map_.erase(it);
		delete node;

		return true;
	}

	// Removes every entry. Stats are kept.
	void clear()
	{
		Node *current = head_; // holds node being deleted
		Node *nextNode;		   // holds next node before deleting

		// walk the list and delete every node
		while (current != nullptr)
		{
			nextNode = current->next;
			delete current;
			current = nextNode;
		}

		head_ = nullptr;
		tail_ = nullptr;
		map_.clear();
	}

	std::size_t size() const noexcept { return map_.size(); }
	std::size_t capacity() const noexcept { return capacity_; }
	Stats stats() const noexcept { return stats_; }

	// Keys from most to least recently used
	std::vector<Key> keys_mru_to_lru() const
	{
		std::vector<Key> out;
		for (Node *n = head_; n != nullptr; n = n->next)
			out.push_back(n->key);
		return out;
	}

private:
	struct Node
	{
		Key key;
		Value value;
		Node *prev;
		Node *next;
	};

	// takes a node out of the list without deleting it
	void unlinkNode(Node *node)
	{
		// node has a previous node so it skips over this node
		if (node->prev != nullptr)
		{
			node->prev->next = node->next;
		}
		// node was the head so the head moves to the next node
		else
		{
			head_ = node->next;
		}

		// node has a next node so it skips back over this node
		if (node->next != nullptr)
		{
			node->next->prev = node->prev;
		}
		// node was the tail so the tail moves to the previous node
		else
		{
			tail_ = node->prev;
		}

		node->prev = nullptr;
		node->next = nullptr;
	}

	// puts a node at the front of the list, most recently used
	void pushFront(Node *node)
	{
		node->prev = nullptr;
		node->next = head_;

		// list had nodes so the old head points back to the new one
		if (head_ != nullptr)
		{
			head_->prev = node;
		}
		// list was empty so the new node is also the tail
		else
		{
			tail_ = node;
		}

		head_ = node;
	}

	std::unordered_map<Key, Node *, Hash> map_;
	Node *head_ = nullptr;
	Node *tail_ = nullptr;
	std::size_t capacity_;
	Stats stats_;
};
