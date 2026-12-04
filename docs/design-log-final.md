# Final Project Design Log

**Author:** Diego Mejia ·
**P2 code used:** instructor reference ·
**P3 code used:** instructor reference
**Tools used:** g++ and the provided tests. I used an AI assistant to explain concepts (heaps, LRU pointer updates, three-color DFS).

## 1. LRU cache

The cache uses an unordered*map from each key to its node, plus a doubly linked list that keeps the usage order. head* is the most recently used node and tail\_ is the least recently used. unlinkNode takes a node out of the list without deleting it, and pushFront puts a node at the front.

(a) get() hit on a middle node X. P is the node before X, N is the node after X, and H is the current head. X is a middle node, so P and N both exist and X is not the head.

map.find(key) returns an iterator it, and X is it->second, so the list is never searched.

unlinkNode(X):

1. P->next = N
2. N->prev = P
3. X->prev = nullptr
4. X->next = nullptr

pushFront(X):

5. X->prev = nullptr (sets it again)
6. X->next = H
7. H->prev = X
8. head\_ = X

tail\_ does not change. The map does not change either, because X's key and address stay the same.

## 2. Heap and top_k

top_k uses a min-heap that holds at most k items. Items are added directly until the heap is full. The root is the smallest of the k largest items found so far. If a new item is bigger than the root, the root is removed and the new item is added. Otherwise, the item is skipped.

For 2 ≤ k ≤ n, the time complexity is O(n log k) because there are n items to check, and pushing or popping takes O(log k). Emptying the heap takes O(k log k), and reversing the result takes O(k). A full sort takes O(n log n) because it sorts every item. When k is 0, the function returns immediately, and when k is 1, it takes O(n).

I tested both methods using 100,000 random integers with seed 309, using g++ with -g, no optimization and without ASan. The median times over five runs were:

| method             | time    |
| ------------------ | ------- |
| `top_k`, k = 10    | 4.0 ms  |
| `std::sort`, all n | 31.5 ms |

top_k was about 8 times faster.

## 3. BST height

| Insertion order         | Height |
| ----------------------- | ------ |
| Sequential ids (1–1000) | 1000   |
| Shuffled ids (seed 309) | 25     |

The smallest possible height for 1000 nodes is 10, since 2^10 − 1 = 1023 ≥ 1000.

When IDs are inserted in order, each new ID is bigger than all the previous ones. Every insert goes right until it reaches the last node. The tree behaves like a linked list, which is why its height is 1000.

find() follows a path from the root to the requested node. Finding ID 1000 in the sequential tree visits all 1000 nodes. Searching, inserting and removing therefore become O(n) in the worst case. Building the sequential tree takes O(n²).

I also measured 20,000 lookups (every id 20 times) using -g and no optimization.

| Tree       | Time   |
| ---------- | ------ |
| Sequential | 91 ms  |
| Shuffled   | 2.7 ms |

The sequential tree took about 34 times longer.

An AVL tree would fix this by using rotations to keep the tree balanced. If the absolute difference between the left and right subtree heights reaches 2, rotations are used to restore balance. This keeps searching, inserting and removing O(log n) when node heights are maintained efficiently. Shuffling is not a practical fix because the memory store assigns IDs in sequential order.

## 4. Three colors in DFS

- **White:** not visited yet
- **Gray:** on the current path
- **Black:** finished

Only an edge to a gray node means there is a cycle. An edge to a black node means the node has already been processed.

Example:

a requires b and c
b requires d
c requires d

DFS visits a, b and d, then finishes d. When it visits c, it finds d again. If every visited node was treated as a cycle, this would incorrectly report one. With three colors, d is black, so it is skipped.

The load order is d b c a.

## 5. Inverted index vs. linear scan

Each document contains 12 randomly selected words, and each query has 2 words. The times are the average of 200 queries.

| documents | index (ms/query) | linear (ms/query) |
| --------- | ---------------- | ----------------- |
| 100       | 0.0016           | 0.4488            |
| 1,000     | 0.0051           | 4.4534            |
| 5,000     | 0.0156           | 23.2050           |

The linear scan reads every document for every query, so 10 times more documents takes about 10 times longer. The index only looks at the lists for the two query words, so its time grows much more slowly. At 5,000 documents the index was about 1,500 times faster.

## 6. Threat model

The default policy chain blocks forbidden command patterns and programs that are not on the allowlist. It requires confirmation for git, make, g++ and python3, and limits requests to five per 60 seconds. However, it does not control what an allowed program could do if actually executed. For example, an approved Python command could delete files, and cat could read files accessible to the user. Commands in this project are simulated, so these risks describe what could happen in a real execution environment.

## 7. What I would do differently

In top_k, replacing the root requires a pop followed by a push, which means percolating down and then up. I would add a replaceTop function that replaces the root directly and only percolates down once. This would reduce the number of heap operations while keeping the same time complexity.
