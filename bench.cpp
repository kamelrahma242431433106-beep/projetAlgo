// // FILE: bench.cpp -- the benchmark program (main entry point) of the project.
// It loads the dataset folders, runs every knapsack algorithm on the instances,
// measures execution time and peak heap memory, checks that each solution is correct,
// and writes one line per run into results.csv (which plots.py reads afterwards).

// ============================================================
//  bench.cpp : banc d'essai Knapsack (0/1 et fractionnaire)
//
//  Compilation (MinGW) :
//    g++ -O2 -std=c++17 -pthread bench.cpp algos.cpp -o bench -Wl,--stack,536870912
//  Compilation (MSVC) :
//    cl /O2 /EHsc /std:c++17 bench.cpp algos.cpp /link /STACK:536870912
//
//  Utilisation :
//    bench <dossier_dataset> [nom_algo | all]
//  Exemple : bench "C:\Users\...\Downloads\knapsack_dataset_students" all
//
//  Resultat : results.csv  (reprise automatique : les lignes deja presentes sont sautees)
// ============================================================
#include "ks.h"  // Project header: shared types (ll, Result01, ResultFrac) and algorithm prototypes
#include <algorithm>  // sort, max, count, replace
#include <atomic>  // atomic variables, used for the memory counters
#include <cmath>  // fabs and llround
#include <cstdio>  // snprintf, used to format numbers
#include <cstdlib>  // malloc, free and _Exit
#include <filesystem>  // Browsing folders and files (C++17 filesystem)
#include <fstream>  // ifstream / ofstream to read and write files
#include <functional>  // std::function, to store lambdas as parameters
#include <iostream>  // cout and cerr for console output
#include <map>  // std::map, a sorted key -> value dictionary
#include <mutex>  // mutex and lock_guard, to protect data shared between threads
#include <new>  // bad_alloc and the operator new declarations
#include <numeric>  // iota, which fills a vector with 0, 1, 2, ...
#include <set>  // std::set, a collection of unique values
#include <sstream>  // String streams
#include <stdexcept>  // runtime_error and length_error exceptions
#include <string>  // The std::string type
#include <thread>  // Threads, used by the watchdog
#include <unordered_map>  // Hash map, to find an instance quickly by its id
using namespace std;  // Lets us write vector instead of std::vector
namespace fs = std::filesystem;  // fs is a short alias for the filesystem namespace
using Clock = chrono::steady_clock;  // Clock is a short alias for a clock that never goes backwards

// ===================== PARAMETRES (a ajuster) =====================
static const double TIMEOUT_S     = 30;   // temps max par execution (secondes) -- Time limit for one execution, in seconds
static const double GRACE_S       = 5;    // delai avant arret force si l'algo n'appelle pas ks_check() -- Extra tolerance before the watchdog kills the program
static const int    REPEATS       = 10;    // nb d'executions pour la moyenne (si la 1ere dure < 1 s) -- Number of runs used to compute the average time
static const int    TIMEOUT_STOP  = 2;    // apres 2 timeouts a une taille n, l'algo n'est plus lance pour n' >= n -- Number of failures at a size n after which the algorithm is skipped
static const int    MAX_INST_EXH  = 10;   // nb d'instances par n pour les algos exhaustifs (reparties sur toute la liste, 0 = toutes) -- Maximum instances per size for the exhaustive algorithms
static const int    MAX_INST_OTHER= 50;   // idem pour la PD et les gloutons (0 = toutes) -- Maximum instances per size for DP and greedy algorithms
static const char*  OUT_FILE      = "results.csv";  // Name of the CSV results file
// ==================================================================

Clock::time_point g_deadline = Clock::time_point::max();  // Global deadline read by ks_check(); "no limit" until setDeadline() is called

// ---------- mesure de la memoire (tas) : remplace new/delete ----------
// Sous Windows/MinGW, ceci exige un lien statique (-static). Si le programme plante au demarrage
// (code de sortie -1073740940), compiler avec -DNO_HEAP_TRACKING : la colonne memoire vaudra alors 0.
static atomic<size_t> g_cur{0}, g_peak{0};  // Bytes currently allocated (g_cur) and highest value reached (g_peak)
#ifndef NO_HEAP_TRACKING  // Compile this tracking code only if NO_HEAP_TRACKING is not defined
void* operator new(size_t n) {  // Our own version of new: called for every dynamic allocation
    void* p = malloc(n + 16);  // Allocate the requested size plus 16 extra bytes to remember the size
    if (!p) throw bad_alloc();  // If malloc failed, throw the standard out-of-memory exception
    *static_cast<size_t*>(p) = n;  // Store the block size at the beginning of the block
    size_t c = g_cur.fetch_add(n) + n, pk = g_peak.load();  // Add n to the current total (c) and read the current peak (pk)
    while (c > pk && !g_peak.compare_exchange_weak(pk, c)) {}  // If the total beats the peak, update the peak safely across threads
    return static_cast<char*>(p) + 16;  // Return the address just after the 16 hidden bytes
}  // End of operator new
void operator delete(void* q) noexcept {  // Our own version of delete: called to free memory
    if (!q) return;  // Deleting a null pointer does nothing
    char* p = static_cast<char*>(q) - 16;  // Go back 16 bytes to the real start of the block
    g_cur.fetch_sub(*reinterpret_cast<size_t*>(p));  // Read the stored size and subtract it from the current total
    free(p);  // Really free the memory
}  // End of operator delete
void operator delete(void* q, size_t) noexcept { operator delete(q); }  // Sized delete (C++14): simply reuse the version above
#endif  // End of the #ifndef NO_HEAP_TRACKING block

// ---------- structures ----------
struct Instance { string id, family; int n = 0; ll W = 0; ll ref = -1; vector<ll> v, w; };   // v = profit, w = weight -- One problem instance: id, family, item count n, capacity W, known optimum ref (-1 = unknown), values v and weights w
struct Job { string algo; int n = 0; string id; ll W = 0; string ref, family; };  // Description of the run in progress, used to write its CSV row

static mutex g_mx;  // Lock protecting the variables shared with the watchdog thread
static bool g_active = false;  // True while an algorithm is running
static Job g_job;  // The run currently being executed
static Clock::time_point g_start;  // Time at which that run started
static ofstream g_out;  // Output stream of results.csv
static set<string> g_done;  // Keys of the runs already present in results.csv (for resuming)
static map<string, int> g_tmo, g_blocked;  // g_tmo counts failures per "algo|n"; g_blocked stores the size from which an algo is skipped

static string fmt(double x, const char* f = "%.10g") { char b[64]; snprintf(b, sizeof b, f, x); return b; }  // Converts a double to a string using a printf-style format

static void writeRow(const Job& j, int reps, const string& time, double memKB, const string& status,  // Writes one result line: run info, repetitions, time, memory, status
                     const string& value, const string& valid, const string& match, size_t sel) {  // ...then returned value, validity, match with reference and number of selected items
    g_out << j.algo << ',' << j.n << ',' << j.id << ',' << j.W << ',' << reps << ',' << time << ',' << fmt(memKB, "%.3f") << ','  // Write algorithm, n, instance id, capacity, repetitions, time and memory in KB
          << status << ',' << value << ',' << j.ref << ',' << valid << ',' << match << ',' << sel << ',' << j.family << '\n';  // Write status, value, reference, valid, match, selected count and family, then end the line
}  // End of writeRow

static void noteFail(const string& algo, int n) {  // Records a TIMEOUT or MEMORY failure of an algorithm at size n
    if (++g_tmo[algo + "|" + to_string(n)] >= TIMEOUT_STOP) {  // Increment the failure counter for (algo, n) and test whether the limit is reached
        auto it = g_blocked.find(algo);  // Look for an existing blocking size for this algorithm
        if (it == g_blocked.end() || n < it->second) g_blocked[algo] = n;  // Keep the smallest size at which the algorithm must be blocked
    }  // End of the if
}  // End of noteFail
static bool isBlocked(const string& algo, int n) {  // Tells whether an algorithm must be skipped for size n
    auto it = g_blocked.find(algo);  // Search for the algorithm in the blocked list
    return it != g_blocked.end() && n >= it->second;  // Blocked if found and n is at least the blocking size
}  // End of isBlocked

// Watchdog : si un algo ne s'arrete pas (pas de ks_check), on note TIMEOUT et on quitte avec le code 42.
static void watchdog() {  // Function run by a separate thread that monitors the current execution
    for (;;) {  // Infinite loop
        this_thread::sleep_for(chrono::milliseconds(200));  // Wait 200 ms between two checks
        lock_guard<mutex> lk(g_mx);  // Lock the shared data (unlocked automatically at the end of each iteration)
        if (g_active && chrono::duration<double>(Clock::now() - g_start).count() > TIMEOUT_S + GRACE_S) {  // Is a run active and has it exceeded the time limit plus the tolerance?
            writeRow(g_job, 0, "", 0, "TIMEOUT", "", "NA", "NA", 0);  // Save a TIMEOUT line for this run
            g_out.flush();  // Force the line to be written to disk
            cerr << "[watchdog] " << g_job.algo << " n=" << g_job.n << " : arret force (relance automatique via run.bat)\n";  // Print a warning message
            _Exit(42);  // Exit immediately with code 42, so that run.bat restarts the program
        }  // End of the if
    }  // End of the infinite loop
}  // End of watchdog

static void setDeadline() {  // Starts the time limit for one execution
    g_deadline = Clock::now() + chrono::duration_cast<Clock::duration>(chrono::duration<double>(TIMEOUT_S));  // Deadline = now + TIMEOUT_S seconds
}  // End of setDeadline

// ---------- execution + mesure d'un algorithme sur une instance ----------
template <class R, class F, class Check>  // Template: R = result type, F = algorithm type, Check = verification function type
static void runOne(const string& algo, const Instance& in, const string& ref, F f, Check check) {  // Runs algorithm f on one instance, measures it, verifies it and logs it
    Job job{algo, in.n, in.id, in.W, ref, in.family};  // Build the description of this run
    { lock_guard<mutex> lk(g_mx); g_job = job; g_start = Clock::now(); g_active = true; }  // Under the lock, publish the run to the watchdog and mark it active
    string status = "OK", value, valid = "NA", match = "NA", time;  // Default values of the CSV fields
    size_t sel = 0; double memKB = 0; int reps = 0;  // Number of selected items, memory in KB and number of repetitions
    try {  // Start of the block that may throw (timeout, memory, error)
        size_t base = g_cur.load(); g_peak.store(base);  // Remember the memory already used and reset the peak to that level
        setDeadline();  // Start the time limit
        auto t0 = Clock::now();  // Start the stopwatch
        R r = f(in.v, in.w, in.W);  // Run the algorithm on the values, weights and capacity
        double ms = chrono::duration<double, milli>(Clock::now() - t0).count();  // Elapsed time in milliseconds
        memKB = (g_peak.load() - base) / 1024.0;  // Extra memory used by the algorithm, converted to KB
        check(r, value, valid, match, sel);  // Verify the solution and fill value, valid, match and sel
        double total = ms; reps = 1;  // Initialize the total time with the first run
        if (ms < 1000)  // Repeat only fast runs (under 1 second)
            for (int k = 1; k < REPEATS; k++) {  // Run it REPEATS - 1 more times
                setDeadline();  // Restart the time limit
                auto t1 = Clock::now();  // Start the stopwatch again
                R r2 = f(in.v, in.w, in.W);  // Run the algorithm again
                total += chrono::duration<double, milli>(Clock::now() - t1).count();  // Add this duration to the total
                reps++;  // Count this repetition
            }  // End of the for loop
        time = fmt(total / reps, "%.4f");  // Average time, formatted with 4 decimals
    }  // End of the try block
    catch (const TimeoutEx&)   { status = "TIMEOUT"; }  // The time limit was exceeded inside the algorithm
    catch (const bad_alloc&)   { status = "MEMORY"; }  // Not enough memory
    catch (const length_error&){ status = "MEMORY"; }  // A container was asked to be too large: also a memory problem
    catch (const runtime_error&){ status = "MEMORY"; }   // ex. "BFS memory limit" leve par bfs() -- runtime_error is treated as a memory problem
    catch (...)                { status = "ERROR"; }  // Any other exception
    {  // Block that limits the lifetime of the lock
        lock_guard<mutex> lk(g_mx);  // Lock the shared data
        g_active = false;  // The run is finished, so the watchdog can ignore it
        writeRow(job, reps, time, memKB, status, value, valid, match, sel);  // Write the result line
        g_out.flush();  // Flush to disk so nothing is lost if the program stops
    }  // End of the locked block
    if (status == "TIMEOUT" || status == "MEMORY") noteFail(algo, in.n);  // Count the failure if it was a timeout or a memory problem
}  // End of runOne

// ---------- lecture CSV (en flux : les fichiers items peuvent etre tres gros) ----------
static string trim(string s) {  // Removes the BOM, surrounding spaces and quotes from a string
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s.erase(0, 3);  // Erase the 3-byte UTF-8 BOM if the string starts with it
    size_t a = 0, b = s.size();  // a = start index, b = end index of the useful part
    while (a < b && (isspace((unsigned char)s[a]) || s[a] == '"')) a++;  // Move the start forward past spaces and quotes
    while (b > a && (isspace((unsigned char)s[b - 1]) || s[b - 1] == '"')) b--;  // Move the end backward past spaces and quotes
    return s.substr(a, b - a);  // Return the cleaned substring
}  // End of trim
static vector<string> split(const string& line, char d) {  // Cuts a line into fields separated by the character d
    vector<string> r; size_t a = 0;  // r receives the fields, a is the start of the current field
    for (;;) {  // Loop until the last field
        size_t b = line.find(d, a);  // Find the next separator
        r.push_back(trim(line.substr(a, b == string::npos ? string::npos : b - a)));  // Extract the field, clean it and add it to the list
        if (b == string::npos) break;  // No more separator: stop
        a = b + 1;  // The next field starts after the separator
    }  // End of the for loop
    return r;  // Return the fields
}  // End of split
// Lit l'en-tete (en minuscules) puis appelle onRow pour chaque ligne.
static bool readCsv(const string& path, vector<string>& header, const function<void(const vector<string>&)>& onRow) {  // Reads a CSV file: fills the header and calls onRow for every data line
    ifstream f(path);  // Open the file
    if (!f) return false;  // Return false if it cannot be opened
    string line;  // Buffer for one line
    if (!getline(f, line)) return false;  // Return false if the file is empty
    char d = count(line.begin(), line.end(), ';') > count(line.begin(), line.end(), ',') ? ';' : ',';   // CSV Excel FR = ';' -- Guess the separator: ';' if it appears more often than ',' in the header
    header = split(line, d);  // Split the header line into column names
    for (auto& h : header) for (auto& c : h) c = (char)tolower((unsigned char)c);  // Convert every column name to lowercase
    while (getline(f, line)) { if (line.empty() || line == "\r") continue; onRow(split(line, d)); }  // Read line by line, skip empty lines and send the fields to onRow
    return true;  // Success
}  // End of readCsv
static ll toLL(string s) { replace(s.begin(), s.end(), ',', '.'); return llround(stod(s)); }  // Converts text to an integer (accepts a decimal comma and rounds)

static int findCol(const vector<string>& h, initializer_list<const char*> names) {  // Returns the index of the column matching one of the given names
    for (auto nm : names) for (size_t i = 0; i < h.size(); i++) if (h[i] == nm) return (int)i;          // nom exact -- First pass: look for an exact name
    for (auto nm : names) { string s = nm; if (s.size() < 4) continue;  // Second pass: ignore names shorter than 4 characters
        for (size_t i = 0; i < h.size(); i++) if (h[i].find(s) != string::npos) return (int)i; }        // nom contenu -- Look for a column whose name contains the searched word
    return -1;  // -1 means the column was not found
}  // End of findCol
static string join(const vector<string>& h) { string s; for (auto& x : h) s += "[" + x + "] "; return s; }  // Joins the column names into "[a] [b] " for messages

// Charge instances_nXXXX.csv + items_nXXXX.csv d'un dossier knapsack_nXXXX
// instances : instance_id, family, n, replicate, capacity      items : instance_id, item_index, weight, profit
static bool loadFolder(const fs::path& dir, vector<Instance>& out, bool verbose) {  // Loads all instances of one size folder into the vector out
    string tag = dir.filename().string().substr(9);   // "n0010" -- Take the folder name without "knapsack_" (for example n0010)
    string p1 = (dir / ("instances_" + tag + ".csv")).string(), p2 = (dir / ("items_" + tag + ".csv")).string();  // Build the paths of the instances file and the items file
    vector<string> h1, h2; vector<vector<string>> r1;  // h1, h2 = headers of both files; r1 = rows of the instances file
    if (!readCsv(p1, h1, [&](const vector<string>& r) { r1.push_back(r); })) { cerr << "Fichier introuvable : " << p1 << "\n"; return false; }  // Read the instances file, or report that it is missing
    int idc = findCol(h1, {"instance_id", "instance", "id", "name"});  // Column of the instance id
    int capc = findCol(h1, {"capacity", "cap", "w"});  // Column of the capacity
    int famc = findCol(h1, {"family", "type", "class"});  // Column of the family
    int refc = findCol(h1, {"optimal_value", "opt_value", "optimal", "reference", "best", "opt", "ref"});   // optionnel -- Column of the reference (optimal) value
    if (idc < 0 || capc < 0) { cerr << "Colonnes non reconnues dans instances : " << join(h1) << "\n"; return false; }  // The id and capacity columns are mandatory
    unordered_map<string, size_t> pos;  // pos maps an instance id to its position in out
    for (auto& r : r1) {  // Go through every instance row
        if ((int)r.size() <= max(idc, capc)) continue;  // Skip incomplete rows
        Instance in; in.id = r[idc]; in.W = toLL(r[capc]);  // Create the instance with its id and capacity
        if (famc >= 0 && famc < (int)r.size()) in.family = r[famc];  // Store the family if the column exists
        if (refc >= 0 && refc < (int)r.size() && !r[refc].empty()) { try { in.ref = toLL(r[refc]); } catch (...) {} }  // Store the optimal value if present; ignore it if it is not a number
        pos[in.id] = out.size(); out.push_back(in);  // Remember the position, then add the instance to the list
    }  // End of the for loop
    int iid = -1, vc = -1, wc = -1; bool init = false;  // Indexes of the item columns, and a flag saying whether they were found
    auto cols = [&]() { iid = findCol(h2, {"instance_id", "instance"}); vc = findCol(h2, {"profit", "value", "v"}); wc = findCol(h2, {"weight", "w"}); init = true; };  // Lambda that locates the id, profit and weight columns of the items file
    if (!readCsv(p2, h2, [&](const vector<string>& r) {  // Read the items file line by line (the file can be very large)
            if (!init) cols();  // On the first row, locate the columns
            if (iid < 0 || vc < 0 || wc < 0 || (int)r.size() <= max({iid, vc, wc})) return;  // Skip the row if columns are missing or the row is incomplete
            auto it = pos.find(r[iid]);  // Find the instance this item belongs to
            if (it == pos.end()) return;  // Ignore items of unknown instances
            out[it->second].v.push_back(toLL(r[vc]));  // Add the item's profit to the instance
            out[it->second].w.push_back(toLL(r[wc]));  // Add the item's weight to the instance
        })) { cerr << "Fichier introuvable : " << p2 << "\n"; return false; }  // End of the row lambda; report if the items file is missing
    if (!init) cols();  // If the file had no data row, locate the columns now
    if (verbose)  // Only in verbose mode (first folder)
        cout << "En-tetes instances : " << join(h1) << "\nEn-tetes items     : " << join(h2) << "\n"  // Print both headers
             << "Colonnes utilisees -> instances: id=" << idc << " capacite=" << capc << " famille=" << famc << " reference=" << refc  // Print which column is used for each instance field
             << " | items: id=" << iid << " profit=" << vc << " poids=" << wc << "  (-1 = non trouvee)\n";  // Print which column is used for each item field
    if (iid < 0 || vc < 0 || wc < 0) { cerr << "Colonnes non reconnues dans items : " << join(h2) << "\n"; return false; }  // Stop if a mandatory item column was not found
    return true;  // Loading succeeded
}  // End of loadFolder

// Reference independante pour le knapsack fractionnaire (tri par ratio)
static double fracRef(const Instance& in) {  // Computes the optimal fractional value, used to check the greedy algorithms
    int n = (int)in.v.size(); vector<int> idx(n); iota(idx.begin(), idx.end(), 0);  // n items; idx = the list of indexes 0, 1, ..., n-1
    sort(idx.begin(), idx.end(), [&](int a, int b) { return (double)in.v[a] * in.w[b] > (double)in.v[b] * in.w[a]; });  // Sort by decreasing profit/weight ratio (cross multiplication avoids division)
    double rem = (double)in.W, val = 0;  // rem = remaining capacity, val = accumulated value
    for (int i : idx) {  // Take the items in ratio order
        if (rem <= 0) break;  // Stop when the knapsack is full
        if ((double)in.w[i] <= rem) { val += in.v[i]; rem -= in.w[i]; }  // The whole item fits: take it and reduce the capacity
        else { val += rem / in.w[i] * in.v[i]; rem = 0; }  // Otherwise take only the fraction that fits, and the knapsack is full
    }  // End of the for loop
    return val;  // Return the optimal fractional value
}  // End of fracRef

static vector<pair<int, fs::path>> collect(const fs::path& root) {  // Returns the (size, path) pairs of the knapsack_n folders inside root
    vector<pair<int, fs::path>> r;  // Result list
    if (!fs::exists(root)) return r;  // Return an empty list if the path does not exist
    for (auto& e : fs::directory_iterator(root)) {  // Go through everything inside root
        string name = e.path().filename().string();  // Name of the current file or folder
        if (e.is_directory() && name.rfind("knapsack_n", 0) == 0) r.push_back({stoi(name.substr(10)), e.path()});  // If it is a folder starting with "knapsack_n", store its size and path
    }  // End of the for loop
    sort(r.begin(), r.end());  // Sort by increasing size
    return r;  // Return the folders
}  // End of collect

int main(int argc, char** argv) {  // Program entry point; argv holds the command-line arguments
    string root = argc > 1 ? argv[1] : ".";  // First argument: dataset folder (current folder by default)
    string filter = argc > 2 ? argv[2] : "all";  // Second argument: algorithm name, or "all" by default

    // cherche les dossiers knapsack_nXXXX dans root, ou dans ses sous-dossiers (dossiers imbriques)
    function<vector<pair<int, fs::path>>(const fs::path&, int)> findFolders = [&](const fs::path& d, int depth) {  // Recursive lambda that searches for the dataset folders, down to a given depth
        auto r = collect(d);  // Look in the current directory
        if (!r.empty() || depth == 0 || !fs::exists(d)) return r;  // Stop if something was found, the depth is exhausted or the path does not exist
        for (auto& e : fs::directory_iterator(d))  // Otherwise go through the subfolders
            if (e.is_directory()) { r = findFolders(e.path(), depth - 1); if (!r.empty()) break; }  // Search each subfolder and stop at the first one that contains results
        return r;  // Return what was found
    };  // End of the lambda
    auto folders = findFolders(root, 3);  // Search up to 3 levels deep
    if (folders.empty()) { cerr << "Aucun dossier knapsack_nXXXX trouve dans " << root << "\n"; return 1; }  // Quit with error code 1 if no dataset folder was found

    // Reprise : relire results.csv existant
    {  // Block that closes the old file when it ends
        ifstream old(OUT_FILE); string line; getline(old, line);  // Open the existing results file and skip its header line
        while (getline(old, line)) {  // Read each previous result
            auto f = split(line, ',');  // Split it into fields
            if (f.size() < 8) continue;  // Ignore incomplete lines
            g_done.insert(f[0] + "|" + f[1] + "|" + f[2]);  // Remember that (algo, n, instance) is already done
            if (f[7] == "TIMEOUT" || f[7] == "MEMORY") noteFail(f[0], stoi(f[1]));  // Restore the previous failures so blocked algorithms stay blocked
        }  // End of the while loop
    }  // End of the resume block
    bool fresh = !fs::exists(OUT_FILE) || fs::file_size(OUT_FILE) == 0;  // The file is new if it does not exist or is empty
    g_out.open(OUT_FILE, ios::app);  // Open it in append mode
    if (fresh) g_out << "algo,n,instance_id,capacity,repeats,time_ms,peak_heap_kb,status,value,ref,valid,matches_ref,selected_count,family\n";  // Write the column titles only for a new file
    thread(watchdog).detach();  // Start the watchdog thread and let it run independently

    // Registre des algorithmes (decommenter au fur et a mesure que tes collegues terminent)
    struct A01 { string name; Result01 (*f)(const vector<ll>&, const vector<ll>&, ll); int maxInst; };  // Description of a 0/1 algorithm: name, function pointer, instance limit
    struct AFr { string name; ResultFrac (*f)(const vector<ll>&, const vector<ll>&, ll); };  // Description of a fractional algorithm: name and function pointer
    vector<A01> a01 = {  // List of the 0/1 algorithms
        {"dfs_recursive", dfs_recursive, MAX_INST_EXH},  // Recursive depth-first search
        {"dfs_iterative", dfs_iterative, MAX_INST_EXH},  // Depth-first search with an explicit stack
        {"bfs",           bfs,           MAX_INST_EXH},  // Breadth-first search
        {"dp_topdown",    dp_topdown,    MAX_INST_OTHER},  // Dynamic programming with memoization
        {"dp_bottomup", dp_bottomup, MAX_INST_OTHER},  // Dynamic programming with tabulation
    };  // End of the 0/1 list
    vector<AFr> aFr = {  // List of the fractional (greedy) algorithms
        {"greedy_value", greedy_value}, {"greedy_weight", greedy_weight}, {"greedy_ratio", greedy_ratio},  // The three greedy strategies: by value, by weight and by ratio
    };  // End of the fractional list

    bool first = true;  // Used to print the column details only for the first folder
    for (auto& [n, dir] : folders) {  // Process each size, from the smallest to the largest
        vector<Instance> insts;  // Instances of the current size
        try { if (!loadFolder(dir, insts, first)) continue; }  // Load the folder; skip it if loading fails
        catch (const exception& e) { cerr << "Erreur de lecture " << dir << " : " << e.what() << "\n"; continue; }  // Report a reading error and move to the next folder
        first = false;  // The column details have now been printed
        cout << "== n=" << n << " : " << insts.size() << " instances chargees" << endl;  // Print how many instances were loaded
        for (auto& in : insts) {  // Check every instance
            if ((int)in.v.size() != n) cerr << "Attention : instance " << in.id << " a " << in.v.size() << " objets (attendu " << n << ")\n";  // Warn if the number of items is not the expected n
            in.n = n;  // Set the size of the instance
        }  // End of the for loop

        auto process = [&](const string& name, int maxInst, function<void(const Instance&)> run) {  // Lambda that applies one algorithm to a sample of the instances
            if (filter != "all" && filter != name) return;  // Skip it if the user asked for another algorithm
            // echantillon reparti uniformement sur la liste (couvre toutes les familles)
            size_t total = insts.size(), k = (maxInst > 0 && (size_t)maxInst < total) ? (size_t)maxInst : total;  // total instances available, and k = how many will be used
            int ran = 0; bool skipped = false;  // Count of runs done, and whether the algorithm was skipped
            for (size_t i = 0; i < k; i++) {  // Loop over the k chosen instances
                const Instance& in = insts[i * total / k];  // Pick instances evenly spread over the whole list
                if (isBlocked(name, n)) { skipped = true; break; }  // Stop if the algorithm is blocked at this size
                if (g_done.count(name + "|" + to_string(n) + "|" + in.id)) continue;  // Skip runs already recorded in results.csv
                run(in); ran++;  // Execute the run and count it
            }  // End of the for loop
            cout << "n=" << n << "  " << name << " : " << ran << " executions (sur " << k << " instances)" << (skipped ? "  (saute : timeouts a une taille <= n)" : "") << endl;  // Print a summary for this size and algorithm
        };  // End of the lambda

        for (auto& a : a01)  // For every 0/1 algorithm
            process(a.name, a.maxInst, [&](const Instance& in) {  // Apply it to the sampled instances
                runOne<Result01>(a.name, in, in.ref < 0 ? "" : to_string(in.ref), a.f,  // Run and measure it, passing the known optimum if there is one
                    [&](const Result01& r, string& value, string& valid, string& match, size_t& sel) {  // Verification function for a 0/1 result
                        value = to_string(r.value); sel = r.chosen.size();  // Record the value found and the number of selected items
                        ll w = 0, v = 0; bool ok = true; vector<char> seen(in.v.size(), 0);  // Recompute total weight w and value v; seen detects duplicated items
                        for (int i : r.chosen) {  // Check every selected index
                            if (i < 0 || i >= (int)in.v.size() || seen[i]) { ok = false; break; }  // Invalid if the index is out of range or chosen twice
                            seen[i] = 1; w += in.w[i]; v += in.v[i];  // Mark the item and add its weight and value
                        }  // End of the for loop
                        ok = ok && w <= in.W && v == r.value;  // Valid only if the capacity is respected and the value is consistent
                        valid = ok ? "1" : "0";  // Store 1 if valid, 0 otherwise
                        match = in.ref < 0 ? "NA" : (r.value == in.ref ? "1" : "0");  // Compare with the known optimum (NA if unknown)
                    });  // End of the verification function
            });  // End of the call for this instance

        for (auto& a : aFr)  // For every greedy algorithm
            process(a.name, MAX_INST_OTHER, [&](const Instance& in) {  // Apply it to the sampled instances
                double fr = fracRef(in);  // Compute the optimal fractional reference
                runOne<ResultFrac>(a.name, in, fmt(fr), a.f,  // Run and measure it
                    [&](const ResultFrac& r, string& value, string& valid, string& match, size_t& sel) {  // Verification function for a fractional result
                        value = fmt(r.value); sel = r.chosen.size();  // Record the value found and the number of selected items
                        double w = 0, v = 0; bool ok = true; vector<char> seen(in.v.size(), 0);  // Recompute total weight and value using the fractions
                        for (const auto& pr : r.chosen) {  // Check every (index, fraction) pair
                            int i = pr.first; double f = pr.second;  // i = item index, f = fraction taken
                            if (i < 0 || i >= (int)in.v.size() || seen[i] || f <= 0 || f > 1 + 1e-9) { ok = false; break; }  // Invalid if bad index, duplicate, or fraction outside ]0, 1]
                            seen[i] = 1; w += f * in.w[i]; v += f * in.v[i];  // Mark the item and add its fractional weight and value
                        }  // End of the for loop
                        ok = ok && w <= (double)in.W * (1 + 1e-9) + 1e-6 && fabs(v - r.value) <= 1e-6 * max(1.0, fabs(r.value));  // Check capacity and value, with a small tolerance for rounding errors
                        valid = ok ? "1" : "0";  // Store 1 if valid, 0 otherwise
                        match = fabs(r.value - fr) <= 1e-6 * max(1.0, fr) ? "1" : "0";  // Does the value equal the optimal one (within tolerance)?
                    });  // End of the verification function
            });  // End of the call for this instance
    }  // End of the loop over sizes
    cout << "Termine. Resultats dans " << OUT_FILE << endl;  // Final message
    return 0;  // Exit successfully
}  // End of main