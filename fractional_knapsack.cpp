// FILE: fractional_knapsack.cpp -- solves the fractional knapsack (items can be cut)
// with three greedy strategies: highest value first, lowest weight first,
// and highest value/weight ratio first (the optimal one).

#include <vector>  // Provides std::vector
#include <algorithm>  // Provides std::sort
#include <numeric>  // Numeric algorithms (not actually used in this file)
#include <utility>  // Provides std::pair

typedef long long ll;  // ll is a short name for long long

struct ResultFrac {  // Result of a fractional solution
    double value = 0;  // Total value obtained
    std::vector<std::pair<int, double>> chosen;  // List of (item index, fraction taken)
};  // End of the struct


static ResultFrac fillKnapsack( const std::vector<ll>& v, const std::vector<ll>& w,const std::vector<int>& order,ll W) {  // Fills the knapsack following the given item order (private to this file)
    ResultFrac result;  // Start with an empty result

    if (v.size() != w.size() || W < 0)  // Invalid input: sizes differ or negative capacity
        return result;  // Return the empty result

    for (int i = 0; i < (int)w.size(); i++) {  // Go through all the weights
        if (w[i] < 0)  // A negative weight is invalid
            return ResultFrac{};  // Return an empty result
    }  // End of the for loop

    for (int i = 0; i < (int)w.size(); i++) {  // Look for free items
        if (w[i] == 0 && v[i] > 0) {  // Weight 0 and positive value: always worth taking
            result.value += static_cast<double>(v[i]);  // Add its full value
            result.chosen.push_back({i, 1.0});  // Record it with fraction 1
        }  // End of the if
    }  // End of the for loop

    ll remaining = W;  // Capacity still available

    for (int i : order) {  // Take the items in the order chosen by the strategy

        if (remaining <= 0)  // If the knapsack is full
            break;  // Stop the loop

        if (w[i] <= 0 || v[i] <= 0)  // Items with no weight (already handled) or no value
            continue;  // are skipped

        if (w[i] <= remaining) {  // The whole item fits

            result.value += static_cast<double>(v[i]);  // Add its full value
            result.chosen.push_back({i, 1.0});  // Record it with fraction 1

            remaining -= w[i];  // Reduce the remaining capacity
        }  // End of the if

        else {  // Otherwise only a part of it fits

            double fraction =  // Fraction of the item that can be taken:
                static_cast<double>(remaining) / w[i];  // remaining capacity divided by the item weight

            result.value += static_cast<double>(v[i]) * fraction;  // Add the proportional part of its value
            result.chosen.push_back({i, fraction});  // Record the item with its fraction

            remaining = 0;  // The knapsack is now full
        }  // End of the else
    }  // End of the for loop

    return result;  // Return the solution
}  // End of fillKnapsack


ResultFrac greedy_value(const std::vector<ll>& v, const std::vector<ll>& w, ll W ) {  // Greedy strategy 1: most valuable items first
    int n = v.size();  // n = number of items

    if (v.size() != w.size())  // Check that both lists have the same size
        return ResultFrac{};  // Invalid input: empty result

    std::vector<int> order;  // order will hold the item indexes to sort

    for (int i = 0; i < n; i++) {  // Go through all items
        if (w[i] > 0 && v[i] > 0)  // Keep only items with positive weight and value
            order.push_back(i);  // Add the index
    }  // End of the for loop

    std::sort(order.begin(), order.end(),  // Sort the indexes
        [&](int a, int b) {  // using this comparison function

            if (v[a] != v[b])  // If the values differ
                return v[a] > v[b];  // the larger value comes first

            return a < b;  // Tie: the smaller index comes first
        });  // End of the comparison and of the sort call

    return fillKnapsack(v, w, order, W);  // Fill the knapsack in this order
}  // End of greedy_value

ResultFrac greedy_weight(const std::vector<ll>& v, const std::vector<ll>& w, ll W ) {  // Greedy strategy 2: lightest items first
    int n = v.size();  // n = number of items

    if (v.size() != w.size())  // Check that both lists have the same size
        return ResultFrac{};  // Invalid input: empty result

    std::vector<int> order;  // Item indexes to sort

    for (int i = 0; i < n; i++) {  // Go through all items
        if (w[i] > 0 && v[i] > 0)  // Keep only items with positive weight and value
            order.push_back(i);  // Add the index
    }  // End of the for loop

    std::sort(order.begin(), order.end(),  // Sort the indexes
        [&](int a, int b) {  // using this comparison function

            if (w[a] != w[b])  // If the weights differ
                return w[a] < w[b];  // the smaller weight comes first

            return a < b;  // Tie: the smaller index comes first
        });  // End of the comparison and of the sort call

    return fillKnapsack(v, w, order, W);  // Fill the knapsack in this order
}  // End of greedy_weight


ResultFrac greedy_ratio(const std::vector<ll>& v, const std::vector<ll>& w, ll W ) {  // Greedy strategy 3: best value/weight ratio first
    int n = v.size();  // n = number of items

    if (v.size() != w.size())  // Check that both lists have the same size
        return ResultFrac{};  // Invalid input: empty result

    std::vector<int> order;  // Item indexes to sort

    for (int i = 0; i < n; i++) {  // Go through all items
        if (w[i] > 0 && v[i] > 0)  // Keep only items with positive weight and value
            order.push_back(i);  // Add the index
    }  // End of the for loop

    std::sort(order.begin(), order.end(),  // Sort the indexes
        [&](int a, int b) {  // using this comparison function

            long double ratioA =  // Ratio of item a,
                static_cast<long double>(v[a]) / w[a];  // computed with high precision

            long double ratioB =  // Ratio of item b,
                static_cast<long double>(v[b]) / w[b];  // computed with high precision

            if (ratioA != ratioB)  // If the ratios differ
                return ratioA > ratioB;  // the larger ratio comes first

            return a < b;  // Tie: the smaller index comes first
        });  // End of the comparison and of the sort call

    return fillKnapsack(v, w, order, W);  // Fill the knapsack in this order
}  // End of greedy_ratio