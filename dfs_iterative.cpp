// FILE: dfs_iterative.cpp -- solves the 0/1 knapsack by exhaustive Depth-First Search
// without recursion: an explicit stack stores the nodes still to be explored.

#include "knapsack.h"  // Project header (types, ks_check, prototypes)
#include <stack>  // Provides std::stack
using namespace std;  // Avoid writing std:: everywhere

namespace {  // Anonymous namespace: private to this file
struct Node {  // One node of the decision tree
    int index;  // Index of the next item to decide
    ll weight;  // Current total weight
    ll value;  // Current total value
    vector<int> chosen;  // Indexes of the items taken
};  // End of the struct

}  // End of the namespace

Result01 dfs_iterative(const vector<ll>& v, const vector<ll>& w, ll W) {  // Iterative DFS: v = values, w = weights, W = capacity
    const int n = (int)v.size();  // n = number of items
    Result01 best;  // Best solution found so far
    stack<Node> st;  // LIFO stack of nodes to explore
    st.push({0, 0, 0, {}});  // Push the root node

    while (!st.empty()) {  // Continue while the stack is not empty
        ks_check();  // Stop cleanly if the time limit is exceeded
        Node cur = std::move(st.top());  // Take the node on top of the stack (moved, not copied)
        st.pop();  // Remove it from the stack

        if (cur.index == n) {  // Leaf: all items have been decided
            if (cur.value > best.value) {  // Is it better than the best solution?
                best.value  = cur.value;  // Save the value
                best.chosen = cur.chosen;  // Save the chosen items
            }  // End of the if
            continue;  // Go to the next node
        }  // End of the leaf case
        int i = cur.index;  // i = item to decide

        st.push({i + 1, cur.weight, cur.value, cur.chosen});  // Push the "do not take" child first, so it is explored second

        if (cur.weight + w[i] <= W) {  // If the item fits in the remaining capacity
            Node inc{i + 1, cur.weight + w[i], cur.value + v[i], cur.chosen};  // Create the child that takes item i
            inc.chosen.push_back(i);  // Record item i
            st.push(std::move(inc));  // Push it last, so it is explored first
        }  // End of the if
    }  // End of the while loop
    return best;  // Return the best solution
}  // End of the function