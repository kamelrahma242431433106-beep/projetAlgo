// FILE: bfs.cpp -- solves the 0/1 knapsack by exhaustive Breadth-First Search (BFS).
// It explores the decision tree level by level (item taken or not taken) using a queue,
// and keeps the best complete solution. A node limit protects against running out of memory.

#include "knapsack.h"  // Project header (types, ks_check, prototypes)
#include <queue>  // Provides std::queue
#include <stdexcept>  // Provides std::runtime_error
using namespace std;  // Avoid writing std:: everywhere

namespace {  // Anonymous namespace: what is inside is visible only in this file

const size_t KS_BFS_MAX_NODES = 2000000;  // Maximum number of nodes allowed in the queue
struct Node {  // One node of the decision tree
    int index;  // Index of the next item to decide
    ll weight;  // Total weight of the items taken so far
    ll value;  // Total value of the items taken so far
    vector<int> chosen;  // Indexes of the items taken so far
}; }  // End of the struct and of the namespace

Result01 bfs(const vector<ll>& v, const vector<ll>& w, ll W) {  // BFS function: v = values, w = weights, W = capacity
    const int n = (int)v.size();  // n = number of items
    Result01 best;  // Best solution found so far (value 0 at the start)
    queue<Node> q;  // FIFO queue of nodes to explore
    q.push({0, 0, 0, {}});  // Insert the root: no item decided, weight 0, value 0

    while (!q.empty()) {  // Continue while there are nodes to explore
        ks_check();  // Stop cleanly if the time limit is exceeded
        if (q.size() > KS_BFS_MAX_NODES) throw runtime_error("BFS memory limit");  // Stop if the queue becomes too large

        Node cur = std::move(q.front());  // Take the oldest node (moved, to avoid copying its vector)
        q.pop();  // Remove it from the queue

        if (cur.index == n) {  // Leaf: all items have been decided
            if (cur.value > best.value) {  // Is this solution better than the best one?
                best.value  = cur.value;  // Save its value
                best.chosen = cur.chosen;  // Save its list of items
            }  // End of the if
            continue;  // A leaf has no children: go to the next node
        }  // End of the leaf case
        int i = cur.index;  // i = item to decide at this node

       
        if (cur.weight + w[i] <= W) {  // "Take" branch: only if the item still fits
            Node inc{i + 1, cur.weight + w[i], cur.value + v[i], cur.chosen};  // Create the child that includes item i
            inc.chosen.push_back(i);  // Record item i in its list
            q.push(std::move(inc));  // Add the child to the queue
        }  // End of the if
        q.push({i + 1, cur.weight, cur.value, cur.chosen});  // "Do not take" branch: same weight and value, next item
    }  // End of the while loop
    return best;  // Return the best solution
}  // End of bfs