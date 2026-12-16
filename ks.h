// FILE: ks.h -- common interface of the project. It defines the shared types,
// the timeout mechanism and the signatures that every knapsack algorithm must follow.

#pragma once  // Include this header only once per source file
// ============================================================
//  Interface commune : TOUS les algorithmes doivent respecter ces signatures.
//  - Les indices des objets sont 0-based (0 .. n-1).
//  - Dans les boucles / appels recursifs des algos exhaustifs et de la PD,
//    ajouter l'appel  ks_check();  pour permettre l'arret propre sur timeout.
// ============================================================
#include <chrono>  // Time measurement tools
#include <utility>  // Provides std::pair
#include <vector>  // Provides std::vector

typedef long long ll;  // ll is a short name for long long

struct Result01   { ll value = 0;     std::vector<int> chosen; };                       // indices choisis -- Result of a 0/1 algorithm: total value and chosen items
struct ResultFrac { double value = 0; std::vector<std::pair<int, double>> chosen; };   // (indice, fraction) -- Result of a fractional algorithm: total value and (item, fraction) pairs

struct TimeoutEx {};  // Empty exception type thrown when the time limit is exceeded
extern std::chrono::steady_clock::time_point g_deadline;   // defini dans bench.cpp -- Deadline declared here and shared by all files

inline void ks_check() {  // Function called by the algorithms to check the time limit
    static unsigned c = 0;  // Call counter that keeps its value between calls
    if ((++c & 1023u) == 0 && std::chrono::steady_clock::now() > g_deadline) throw TimeoutEx();  // Every 1024 calls, read the clock and throw if the deadline has passed
}  // End of ks_check

// ---------- 0/1 Knapsack ----------
Result01 dfs_recursive(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // Recursive depth-first search
Result01 dfs_iterative(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // Iterative depth-first search
Result01 bfs(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // Breadth-first search
Result01 dp_topdown(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // Dynamic programming, top-down
Result01 dp_bottomup(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // Dynamic programming, bottom-up

// ---------- Fractional Knapsack ----------
ResultFrac greedy_value(const std::vector<ll>& v, const std::vector<ll>& w, ll W);   // valeur max d'abord -- Greedy by highest value
ResultFrac greedy_weight(const std::vector<ll>& v, const std::vector<ll>& w, ll W);  // poids min d'abord -- Greedy by lowest weight
ResultFrac greedy_ratio(const std::vector<ll>& v, const std::vector<ll>& w, ll W);   // ratio v/w max d'abord -- Greedy by best ratio