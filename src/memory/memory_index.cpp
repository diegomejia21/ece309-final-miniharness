// src/memory/memory_index.cpp
// binary search tree of memory records keyed by id

#include "memory/memory_index.h"

#include <utility>
using namespace std;

MemoryIndex::~MemoryIndex()
{
	destroy(root_);
}

bool MemoryIndex::insert(MemoryRecord rec)
{
	Node *current = root_; // holds the node being compared

	// tree is empty so the new node becomes the root
	if (root_ == nullptr)
	{
		root_ = new Node{move(rec), nullptr, nullptr};
		count_++;
		return true;
	}

	// walk down the tree until there is an open spot
	while (current != nullptr)
	{
		// id is already in the tree, do not add it
		if (rec.id == current->rec.id)
		{
			return false;
		}
		// smaller id goes to the left
		else if (rec.id < current->rec.id)
		{
			if (current->left == nullptr)
			{
				current->left = new Node{move(rec), nullptr, nullptr};
				count_++;
				return true;
			}
			current = current->left;
		}
		// bigger id goes to the right
		else
		{
			if (current->right == nullptr)
			{
				current->right = new Node{move(rec), nullptr, nullptr};
				count_++;
				return true;
			}
			current = current->right;
		}
	}

	return false;
}

const MemoryRecord *MemoryIndex::find(uint64_t id) const
{
	Node *current = root_; // variable to hold the node being compared

	while (current != nullptr)
	{
		// found it
		if (current->rec.id == id)
		{
			return &current->rec;
		}
		// smaller id is on the left
		else if (id < current->rec.id)
		{
			current = current->left;
		}
		// bigger id is on the right
		else
		{
			current = current->right;
		}
	}

	// id is not in the tree
	return nullptr;
}

bool MemoryIndex::remove(uint64_t id)
{
	Node *node = root_;		// node being compared
	Node *parent = nullptr; // parent

	while (node != nullptr)
	{
		// found the node, remove it with whichever case fits
		if (node->rec.id == id)
		{
			if (!removeCase1(parent, node))
			{
				if (!removeCase2(parent, node))
				{
					removeCase3(parent, node);
				}
			}

			delete node;
			count_--;
			return true;
		}
		// smaller id is on the left
		else if (id < node->rec.id)
		{
			parent = node;
			node = node->left;
		}
		// bigger id is on the right
		else
		{
			parent = node;
			node = node->right;
		}
	}

	// id is not in the tree
	return false;
}

// case 1: node is a leaf
bool MemoryIndex::removeCase1(Node *parent, Node *node)
{
	// not a leaf, try case 2
	if (node->left != nullptr || node->right != nullptr)
	{
		return false;
	}

	// node is the root
	if (parent == nullptr)
	{
		root_ = nullptr;
	}
	// node is on the left of its parent
	else if (parent->left == node)
	{
		parent->left = nullptr;
	}
	// node is on the right of its parent
	else
	{
		parent->right = nullptr;
	}

	return true;
}

// case 2: node has one child, the child takes its place
bool MemoryIndex::removeCase2(Node *parent, Node *node)
{
	Node *child; // variable to hold the only child of the node

	// node only has a left child
	if (node->left != nullptr && node->right == nullptr)
	{
		child = node->left;
	}
	// node only has a right child
	else if (node->left == nullptr && node->right != nullptr)
	{
		child = node->right;
	}
	// node has two children, must use case 3
	else
	{
		return false;
	}

	// child becomes the new root
	if (parent == nullptr)
	{
		root_ = child;
	}
	// node was on the left so the child goes on the left
	else if (parent->left == node)
	{
		parent->left = child;
	}
	// node was on the right so the child goes on the right
	else
	{
		parent->right = child;
	}

	return true;
}

// case 3: node has two children, the successor takes its place
void MemoryIndex::removeCase3(Node *parent, Node *node)
{
	Node *succ = node->right; // successor is in the right sub-tree
	Node *prev = node;		  // variable to hold the parent of the successor

	// find the left-most node of the right sub-tree
	while (succ->left != nullptr)
	{
		prev = succ;
		succ = succ->left;
	}

	// take the successor out
	if (!removeCase1(prev, succ))
	{
		removeCase2(prev, succ);
	}

	// put the successor where the node was
	succ->left = node->left;
	succ->right = node->right;

	if (parent == nullptr)
	{
		root_ = succ;
	}
	else if (parent->left == node)
	{
		parent->left = succ;
	}
	else
	{
		parent->right = succ;
	}
}

size_t MemoryIndex::size() const noexcept { return count_; }

size_t MemoryIndex::height() const
{
	return heightOf(root_);
}

void MemoryIndex::for_each_in_order(const function<void(const MemoryRecord &)> &fn) const
{
	inOrder(root_, fn);
}

void MemoryIndex::clear()
{
	destroy(root_);
	root_ = nullptr;
	count_ = 0;
}

// deletes both children before the node
void MemoryIndex::destroy(Node *node)
{
	if (node == nullptr)
	{
		return;
	}

	destroy(node->left);
	destroy(node->right);
	delete node;
}

// empty tree is 0, otherwise 1 plus the taller side
size_t MemoryIndex::heightOf(const Node *node)
{
	size_t leftHeight;	// height of the left side
	size_t rightHeight; // height of the right side

	if (node == nullptr)
	{
		return 0;
	}

	leftHeight = heightOf(node->left);
	rightHeight = heightOf(node->right);

	if (leftHeight > rightHeight)
	{
		return leftHeight + 1;
	}
	return rightHeight + 1;
}

// left side, then the node, then the right side
void MemoryIndex::inOrder(const Node *node, const function<void(const MemoryRecord &)> &fn)
{
	if (node == nullptr)
	{
		return;
	}

	inOrder(node->left, fn);
	fn(node->rec);
	inOrder(node->right, fn);
}
