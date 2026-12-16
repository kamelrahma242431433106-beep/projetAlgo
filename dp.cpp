// FILE: dp.cpp -- solves the 0/1 knapsack with Dynamic Programming, in two versions:
// top-down (recursion + memoization) and bottom-up (iterative tabulation).

// ============================================================
//  dp.cpp  --  Programmation dynamique pour le Knapsack 0/1
//
//  ETAT       f(i, c) = valeur max qu'on peut obtenir avec les objets
//                       i, i+1, ..., n-1  et une capacite restante c.
//  RECURRENCE f(i, c) = f(i+1, c)                                   si w[i] > c
//                       max( f(i+1, c),  v[i] + f(i+1, c - w[i]) )  sinon
//  BASE       f(n, c) = 0  pour tout c   (plus d'objets => valeur 0)
//  REPONSE    f(0, W)
//
//  Complexite temps  : O(n * W)      (pseudo-polynomial)
//  Complexite espace : O(n * W)      (tableau complet, pour reconstruire la solution)
//
//  Si le tableau depasse KS_MEM_LIMIT on leve std::bad_alloc
//  (=> "MEMORY" dans le benchmark : on ne triche pas, on le rapporte).
// ============================================================
#include "knapsack.h"  // Project header (types, ks_check, prototypes)
#include <algorithm>  // Provides std::max and std::reverse
#include <cstdint>  // Provides uint64_t
#include <new>  // Provides std::bad_alloc

// Limite memoire pour le tableau de PD (en octets). Modifiable.
static const unsigned long long KS_MEM_LIMIT = 2000ULL * 1000 * 1000;   // 2 Go -- Memory limit for the DP tables: 2,000,000,000 bytes

// Memoire reellement allouee par les tableaux de la PD lors du DERNIER appel
// (capacity() x taille d'un element). Lue par le benchmark pour la colonne mem_bytes.
// Methode portable : pas besoin de remplacer operator new (dangereux sous Windows).
static unsigned long long g_dp_last_mem = 0;  // Memory allocated by the DP tables during the last call
unsigned long long dp_last_mem_bytes() { return g_dp_last_mem; }  // Function that returns that amount of memory

// ------------------------------------------------------------
//  TOP-DOWN : recursion + memoisation
// ------------------------------------------------------------
namespace {  // Anonymous namespace: private to this file
struct TopDown {  // Object that performs the top-down computation
    const std::vector<ll>& v;  // Item values
    const std::vector<ll>& w;  // Item weights
    int n;  // Number of items
    size_t stride;                 // W + 1 colonnes -- Number of columns of the table
    std::vector<ll> memo;          // memo[i*stride + c], -1 = pas encore calcule -- Table of already computed results

    TopDown(const std::vector<ll>& v_, const std::vector<ll>& w_, ll W)  // Constructor: receives values, weights and capacity
        : v(v_), w(w_), n((int)v_.size()), stride((size_t)W + 1) {  // Initialize the members (W + 1 columns for capacities 0..W)
        unsigned long long bytes = (unsigned long long)n * stride * sizeof(ll);  // Memory needed by the table, in bytes
        if (bytes > KS_MEM_LIMIT) throw std::bad_alloc();  // Give up if it exceeds the limit
        memo.assign((size_t)n * stride, -1);          // lignes 0..n-1 (la ligne n = base, inutile de la stocker) -- Create the table filled with -1 ("not computed")
        g_dp_last_mem = (unsigned long long)memo.capacity() * sizeof(ll);  // Record the memory really allocated
    }  // End of the constructor

    ll f(int i, ll c) {  // f(i, c) = best value using items i..n-1 with remaining capacity c
        ks_check();  // Stop cleanly if the time limit is exceeded
        if (i == n) return 0;                          // CAS DE BASE -- No item left: value 0
        ll& m = memo[(size_t)i * stride + c];  // m refers to the table cell of state (i, c)
        if (m != -1) return m;                         // deja calcule -> on reutilise -- Reuse the stored result
        ll best = f(i + 1, c);                         // choix 1 : ne pas prendre l'objet i -- Value obtained without item i
        if (w[i] <= c)                                 // choix 2 : le prendre (si ca rentre) -- Only if item i fits
            best = std::max(best, v[i] + f(i + 1, c - w[i]));  // Keep the better of "skip" and "take"
        return m = best;  // Store the result in the table and return it
    }  // End of f
};  // End of the struct
}  // namespace -- End of the anonymous namespace

Result01 dp_topdown(const std::vector<ll>& v, const std::vector<ll>& w, ll W) {  // Public top-down function
    TopDown t(v, w, W);  // Build the object and allocate the table
    Result01 res;  // Result to fill
    res.value = t.f(0, W);  // Compute the optimal value for all items and full capacity

    // Reconstruction : on suit le chemin optimal dans la table memo.
    // Si f(i,c) == f(i+1,c) l'objet i n'est pas pris, sinon il est pris.
    ll c = W;  // c = remaining capacity during the reconstruction
    for (int i = 0; i < t.n; i++) {  // Go through the items in order
        ll skip = (i + 1 == t.n) ? 0 : t.memo[(size_t)(i + 1) * t.stride + c];  // Value of the state if item i is skipped (0 after the last item)
        ll cur  = t.memo[(size_t)i * t.stride + c];  // Value of the current state
        if (cur != skip) { res.chosen.push_back(i); c -= w[i]; }  // Different values mean item i was taken: record it and reduce the capacity
    }  // End of the for loop
    return res;  // Return the value and the chosen items
}  // End of dp_topdown

// ------------------------------------------------------------
//  BOTTOM-UP : tabulation iterative
//
//  On calcule les valeurs avec UN SEUL tableau 1D dp[c] (parcours de c en
//  decroissant pour ne pas reutiliser deux fois le meme objet), et on
//  memorise dans une matrice de BITS keep[i][c] = "l'objet i est pris dans
//  la solution optimale de (i, c)".  Ca permet de reconstruire la solution
//  avec n*W/8 octets au lieu de n*W*8 octets.
// ------------------------------------------------------------
Result01 dp_bottomup(const std::vector<ll>& v, const std::vector<ll>& w, ll W) {  // Public bottom-up function
    const int n = (int)v.size();  // n = number of items
    const size_t cols  = (size_t)W + 1;  // Number of capacities, from 0 to W
    const size_t words = (cols + 63) / 64;            // mots de 64 bits par ligne -- Number of 64-bit words needed to store one bit per capacity
    unsigned long long bytes = (unsigned long long)n * words * 8 + cols * sizeof(ll);  // Memory needed: the bit matrix plus the 1D array
    if (bytes > KS_MEM_LIMIT) throw std::bad_alloc();  // Give up if it exceeds the limit

    std::vector<ll> dp(cols, 0);                       // BASE : dp[c] = 0 partout (0 objet considere) -- dp[c] = best value for capacity c, initially 0
    std::vector<uint64_t> keep((size_t)n * words, 0);  // Bit matrix: bit (i, c) says whether item i was taken
    g_dp_last_mem = (unsigned long long)dp.capacity() * sizeof(ll) + (unsigned long long)keep.capacity() * sizeof(uint64_t);  // Record the memory really allocated

    // Ici dp apres l'objet i = meilleure valeur avec les objets 0..i
    // (formulation "prefixe", equivalente a la formulation "suffixe" du top-down).
    for (int i = 0; i < n; i++) {  // Add the items one by one
        uint64_t* row = &keep[(size_t)i * words];  // Pointer to the row of bits of item i
        for (ll c = W; c >= w[i]; c--) {  // Capacities in decreasing order, so item i is used only once
            if ((c & 1023) == 0) ks_check();  // Check the time limit every 1024 capacities
            ll with = dp[c - w[i]] + v[i];  // Value obtained if item i is taken at capacity c
            if (with > dp[c]) { dp[c] = with; row[c >> 6] |= (1ULL << (c & 63)); }  // If better, keep it and set the bit (i, c)
        }  // End of the capacity loop
    }  // End of the item loop

    Result01 res;  // Result to fill
    res.value = dp[W];  // The optimal value is in the last cell
    // Reconstruction : on remonte de l'objet n-1 a 0.
    ll c = W;  // c = remaining capacity during the reconstruction
    for (int i = n - 1; i >= 0; i--) {  // Walk back from the last item to the first
        if (keep[(size_t)i * words + (c >> 6)] >> (c & 63) & 1ULL) {  // Read the bit: was item i taken at capacity c?
            res.chosen.push_back(i);  // Yes: record it
            c -= w[i];  // Remove its weight from the capacity
        }  // End of the if
    }  // End of the for loop
    std::reverse(res.chosen.begin(), res.chosen.end());  // Put the indexes back in increasing order
    return res;  // Return the result
}  // End of dp_bottomup