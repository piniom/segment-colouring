// Checks a strategy file for Builder, straight from the rules of the game.
// Written by Claude, not reviewed by a person. It shares no code with the solvers or with cxx/strategy_check.
//
//   g++ -O2 -std=c++17 check_strategy.cpp -o check_strategy && ./check_strategy FILE [FILE ...]
//
// A position is a string such as [AaBb]: capitals are left ends, small letters right ends, equal letters equal colours, and Builder may
// play only between the brackets. No interval contains another one, so the k-th left end belongs to the k-th right end. A file is
// accepted only if
//   * the empty board is in it,
//   * every move keeps to the rules (between the brackets, no interval in another one, cliques of at most w),
//   * every answer of the Algorithm leads to a position in the file, up to the names of the colours and mirror images,
//   * play cannot go round in a circle.
// A move is "x y" (a new interval with its ends at the places x and y), ">" (the left bracket moves right past the first right end, and
// that interval leaves the board) or "<" (the same from the right).
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

struct Position {
    std::string ends;                         // 'L' and 'R', from left to right
    std::vector<int> colours;                 // of the intervals in order
    int front = 0, back = 0;                  // Builder plays at the places front..back; place i is just before end i
};

void need(bool condition, const std::string& what) { if (!condition) throw std::runtime_error(what); }

Position parse(const std::string& text) {
    Position p;
    std::vector<int> closing;
    size_t open = text.find('['), close = text.find(']');
    need(open != std::string::npos && close != std::string::npos && open < close, "brackets are missing: " + text);
    p.front = open; p.back = close - 1;
    for (char c : text) {
        if (c == '[' || c == ']') continue;
        need(isalpha(c), "cannot read " + text);
        if (isupper(c)) { p.ends += 'L'; p.colours.push_back(c - 'A'); }
        else { p.ends += 'R'; closing.push_back(c - 'a'); }
        need(closing.size() <= p.colours.size(), "a right end without a left end: " + text);
    }
    need(p.colours == closing, "ends do not match: " + text);
    need(p.ends.find('R') >= open && (p.ends.empty() || (int)p.ends.rfind('L') + 1 <= p.back), "an interval lies outside the brackets: " + text);
    return p;
}

Position mirror(const Position& p) {
    Position m;
    m.ends.assign(p.ends.rbegin(), p.ends.rend());
    for (char& c : m.ends) c = c == 'L' ? 'R' : 'L';
    m.colours.assign(p.colours.rbegin(), p.colours.rend());
    m.front = p.ends.size() - p.back; m.back = p.ends.size() - p.front;
    return m;
}

// The same key for all positions that differ only in the names of the colours or are mirror images of each other
typedef std::array<uint64_t, 3> Key;
Key one_side(const Position& p) {
    need(p.colours.size() <= 24, "more than 24 intervals");
    Key k{0, 0, 0};
    for (char c : p.ends) k[0] = k[0] * 2 + (c == 'L');
    k[0] = ((k[0] * 64 + p.front) * 64 + p.back);
    int name[32], names = 0;
    std::fill(name, name + 32, -1);
    for (size_t i = 0; i < p.colours.size(); i++) {
        int& n = name[p.colours[i]];
        if (n < 0) n = names++;
        need(n < 32, "too many colours");
        k[1 + i / 12] = k[1 + i / 12] * 32 + n + 1;
    }
    return k;
}
Key key(const Position& p) { return std::min(one_side(p), one_side(mirror(p))); }
struct Hash { size_t operator()(const Key& k) const { uint64_t h = 0; for (uint64_t x : k) { h = (h ^ x) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; } return h; } };

Position without_first(const Position& p) {
    int end = p.ends.find('R');
    need(end != (int)std::string::npos && end < p.back, "the bracket cannot move past that end");
    Position q;
    q.ends = p.ends.substr(1, end - 1) + p.ends.substr(end + 1);
    q.colours.assign(p.colours.begin() + 1, p.colours.end());
    q.front = end - 1; q.back = p.back - 2;
    return q;
}

// The positions that a move can lead to: one after a bracket has moved, one for every colour that the Algorithm can give after an insert
std::vector<Position> results(const Position& p, const std::string& move, int w, int colours) {
    if (move == ">") return {without_first(p)};
    if (move == "<") return {mirror(without_first(mirror(p)))};
    int x, y;
    need(bool(std::istringstream(move) >> x >> y), "cannot read the move " + move);
    need(p.front <= x && x <= y && y <= p.back, "outside the brackets");
    int begun_x = 0, ended_x = 0, begun_y = 0, ended_y = 0, largest = 0;      // intervals that have begun or ended before the places x and y
    for (int g = 0, begun = 0, ended = 0; g <= y; g++) {
        if (g == x) { begun_x = begun; ended_x = ended; }
        if (g == y) { begun_y = begun; ended_y = ended; }
        if (g >= x) largest = std::max(largest, begun - ended);
        if (g < y) (p.ends[g] == 'L' ? begun : ended)++;
    }
    need(begun_x == ended_y, "one interval would contain another one");       // all that began before it end before it, and no others
    need(largest < w, "a clique would be too large");
    std::vector<bool> used(32), met(32);
    int kinds = 0, fresh = 0;
    for (int c : p.colours) if (!used[c]) { used[c] = true; kinds++; }
    for (int i = ended_x; i < begun_y; i++) met[p.colours[i]] = true;
    while (used[fresh]) fresh++;
    std::vector<Position> out;
    for (int c = 0; c < 32; c++) {
        if (!(used[c] ? !met[c] : c == fresh && kinds < colours)) continue;   // an old colour that it does not meet, or one new colour (they are all alike)
        Position q = p;
        q.ends = p.ends.substr(0, x) + 'L' + p.ends.substr(x, y - x) + 'R' + p.ends.substr(y);
        q.colours.insert(q.colours.begin() + begun_x, c);
        q.back += 2;
        out.push_back(q);
    }
    return out;
}

void check(const std::string& name) {
    std::ifstream file(name);
    std::string line;
    auto next_line = [&] { while (std::getline(file, line)) if (!line.empty() && line[0] != '#' && line[0] != ';') return true; return false; };
    int w = 0, goal = 0;
    need(next_line() && (std::istringstream(line) >> w >> goal), "the first line must be: w C");
    struct Entry { uint64_t offset; int inserts = -1; bool open = false; };    // place of the line in the file; most inserts from here on
    std::unordered_map<Key, Entry, Hash> known;
    std::vector<char> text;                   // all lines one after the other
    while (next_line()) {
        Entry e; e.offset = text.size();
        if (known.emplace(key(parse(line.substr(0, line.find(' ')))), e).second) { text.insert(text.end(), line.begin(), line.end()); text.push_back(0); }
    }
    Key start = key(Position());
    need(known.count(start), "the empty board is missing");
    // a walk over all lines of play from the empty board; "open" positions are on the present line of play
    struct Step { Entry* at; std::vector<Entry*> next; size_t done; int most; bool insert; };
    std::vector<Step> play;
    uint64_t used = 0, inserts = 0; size_t largest = 0;
    auto enter = [&](Entry* e) {
        std::string l = &text[e->offset], where = l.substr(0, l.find(' ')), move = l.substr(l.find(' ') + 1);
        Position p = parse(where);
        Step s{e, {}, 0, 0, move != ">" && move != "<"};
        try {
            for (const Position& q : results(p, move, w, goal - 1)) { auto it = known.find(key(q)); need(it != known.end(), "an answer leads to a position without a move"); s.next.push_back(&it->second); }
        } catch (std::exception& problem) { throw std::runtime_error(l + ": " + problem.what()); }
        e->open = true; used++; inserts += s.insert; largest = std::max(largest, p.colours.size());
        play.push_back(s);
    };
    enter(&known[start]);
    while (!play.empty()) {
        Step& s = play.back();
        if (s.done == s.next.size()) { s.at->inserts = s.most + s.insert; s.at->open = false; play.pop_back(); continue; }
        Entry* n = s.next[s.done];
        need(!n->open, "play can go round in a circle");
        if (n->inserts < 0) { enter(n); continue; }
        s.most = std::max(s.most, n->inserts); s.done++;
    }
    std::cout << name << ": correct. Builder forces " << goal << " colours with cliques of " << w << " in at most " << known[start].inserts << " inserts, never more than " << largest
              << " intervals on the board. " << used << " positions are used (" << inserts << " inserts, " << used - inserts << " drops), " << known.size() << " are in the file.\n";
}

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    for (int i = 1; i < argc; i++) try { check(argv[i]); } catch (std::exception& problem) { std::cout << argv[i] << ": NOT accepted. " << problem.what() << "\n"; return 1; }
}
