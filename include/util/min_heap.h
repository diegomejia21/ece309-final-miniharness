// include/util/min_heap.h
//
// A binary MIN-heap stored in an array (a std::vector), plus top_k(), which
// uses a size-k min-heap to pick the k largest items in O(n log k).

#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap
{
public:
	explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

	// Adds value. O(log n).
	void push(T value)
	{
		// put the new value in the next free spot at the end
		data_.push_back(std::move(value));

		// move it up the tree until the parent is not bigger
		percolateUp(data_.size() - 1);
	}

	// The smallest element. Throws out_of_range if empty. O(1).
	const T &top() const
	{
		// nothing in the heap to look at
		if (data_.empty())
		{
			throw std::out_of_range("MinHeap::top on an empty heap");
		}

		// the smallest value is always at the root
		return data_[0];
	}

	// Removes and returns the smallest element. Throws out_of_range if empty. O(log n).
	T pop()
	{
		// nothing in the heap to remove
		if (data_.empty())
		{
			throw std::out_of_range("MinHeap::pop on an empty heap");
		}

		// variable to hold the root so it can be returned
		T rootValue = std::move(data_[0]);

		// move the last element up to the root and shrink the heap
		if (data_.size() > 1)
		{
			data_[0] = std::move(data_.back());
		}
		data_.pop_back();

		// move the new root down into its spot
		if (!data_.empty())
		{
			percolateDown(0);
		}

		return rootValue;
	}

	std::size_t size() const noexcept { return data_.size(); }
	bool empty() const noexcept { return data_.empty(); }
	void clear() noexcept { data_.clear(); }

private:
	// children of index i are 2i+1 and 2i+2, parent is (i-1)/2

	void percolateUp(std::size_t nodeIndex)
	{
		std::size_t parentIndex; // variable to hold the index of the parent

		// loop until the root is reached
		while (nodeIndex > 0)
		{
			parentIndex = (nodeIndex - 1) / 2;

			// smaller than the parent, so swap them
			if (less_(data_[nodeIndex], data_[parentIndex]))
			{
				std::swap(data_[nodeIndex], data_[parentIndex]);
				nodeIndex = parentIndex;
			}
			// not smaller, so it is in the right spot
			else
			{
				return;
			}
		}
	}

	void percolateDown(std::size_t nodeIndex)
	{
		std::size_t heapSize = data_.size();		// for number of elements
		std::size_t childIndex = 2 * nodeIndex + 1; // first child index
		std::size_t minIndex;						// index of the smaller child

		while (childIndex < heapSize)
		{
			minIndex = childIndex;

			// right child exists and is smaller than the left child
			if (childIndex + 1 < heapSize && less_(data_[childIndex + 1], data_[childIndex]))
			{
				minIndex = childIndex + 1;
			}

			// smaller child is not less than the node, nothing else to do
			if (!less_(data_[minIndex], data_[nodeIndex]))
			{
				return;
			}

			// swap with the smaller child and keep going down
			std::swap(data_[minIndex], data_[nodeIndex]);
			nodeIndex = minIndex;
			childIndex = 2 * nodeIndex + 1;
		}
	}

	std::vector<T> data_;
	Less less_;
};

// Returns the k LARGEST items of items, largest first, keeps a MinHeap of at most k items
template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T> &items, std::size_t k, Less less = Less())
{
	// vector to hold the k largest items
	std::vector<T> result;

	// nothing to pick from
	if (k == 0 || items.empty())
	{
		return result;
	}

	MinHeap<T, Less> heap(less); // heap of the k largest so far, smallest one on top

	for (std::size_t i = 0; i < items.size(); i++)
	{
		// heap is not full yet so just add it
		if (heap.size() < k)
		{
			heap.push(items[i]);
		}
		// item is bigger than the smallest one being kept, swap them out
		else if (less(heap.top(), items[i]))
		{
			heap.pop();
			heap.push(items[i]);
		}
	}

	// take everything out, smallest first
	while (!heap.empty())
	{
		result.push_back(heap.pop());
	}

	// flip it so the largest is first
	std::reverse(result.begin(), result.end());

	return result;
}
