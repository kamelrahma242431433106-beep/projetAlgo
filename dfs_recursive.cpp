// FILE: dfs_recursive.cpp -- solves the 0/1 knapsack by recursive Depth-First Search
// with backtracking: for each item, try taking it, then try leaving it.

#include "knapsack.h"  // Project header (types, ks_check, prototypes)
using namespace std;  // Avoid writing std:: everywhere
namespace {  // Anonymous namespace: private to this file
struct Ctx {  // Context shared by all the recursive calls
    const vector<ll>& v;  // Item values (reference, no copy)
    const vector<ll>& w;  // Item weights (reference, no copy)
    ll W;  // Knapsack capacity
    int n;  // Number of items
    Result01 best;  // Best solution found so far
    vector<int> cur;  // Items taken on the current path
};  // End of the struct

void rec(Ctx& c, int i, ll weight, ll value) {  // Recursive function: decide item i, given the current weight and value
    ks_check();  // Stop cleanly if the time limit is exceeded
    if (i == c.n) {  // Base case: all items have been decided
        if (value > c.best.value) {  // Is this solution better than the best one?
            c.best.value  = value;  // Save the value
            c.best.chosen = c.cur;  // Save a copy of the current items
        }  // End of the if
        return;  // Go back to the previous call
    }  // End of the base case
   
    if (weight + c.w[i] <= c.W) {  // Branch 1: take item i if it fits
        c.cur.push_back(i);  // Add it to the current path
        rec(c, i + 1, weight + c.w[i], value + c.v[i]);  // Explore the following items
        c.cur.pop_back();                         // backtrack -- Remove it to restore the previous state
    }  // End of the if
  
    rec(c, i + 1, weight, value);  // Branch 2: do not take item i
}  // End of rec

}  // End of the namespace

Result01 dfs_recursive(const vector<ll>& v, const vector<ll>& w, ll W) {  // Public function: v = values, w = weights, W = capacity
    Ctx c{v, w, W, (int)v.size(), Result01(), {}};  // Initialize the context with an empty solution
    rec(c, 0, 0, 0);  // Start from item 0 with weight 0 and value 0
    return c.best;  // Return the best solution
}  // End of the function