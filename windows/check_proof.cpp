// Checks a window proof: Builder forces C colours with cliques of at most w.
// Written by Claude, not reviewed by a person. It shares no code with the solvers.
//
//   g++ -O2 -std=c++17 check_proof.cpp -o check_proof && ./check_proof FILE [--show]
//
// A window is a part of a board: AB[abC]c means that the intervals A and B are open at the left cut, then A ends, B ends, an interval
// of colour C begins, and that one is still open at the right cut. The letter is the colour. No interval contains another one, so
// intervals end in the order in which they begin. Builder plays only between the brackets; what lies outside does not matter.
//
// First line of the file: w C. Every other line: its number, a window, the same window with Builder's new interval Z, and for every
// colour that the Algorithm can give to Z the number of an earlier line. With that colour the board must contain the window of that
// line, or its mirror image, where the names of the colours do not matter. "new" stands for all colours that do not occur in the
// window; they are all alike. A line without answers is a win at once: Z meets all C - 1 old colours.
// The last line must be the empty window [], which is the empty board.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

const int END = -1, Z = 'Z' - 'A', NEW = 26;

struct Window {
    std::vector<int> left;                    // colours of the intervals open at the left cut, oldest first
    std::vector<int> events;                  // END: the oldest open interval ends; otherwise an interval of this colour begins
};

struct Interval { int colour, begin, end; };  // places of its two ends among the events; -1: open at the left cut, size: open at the right cut

std::vector<Interval> intervals(const Window& w) {
    std::vector<Interval> all;
    for (int c : w.left) all.push_back({c, -1, (int)w.events.size()});
    size_t oldest = 0;
    for (int i = 0; i < (int)w.events.size(); i++) {
        if (w.events[i] == END) all.at(oldest++).end = i;
        else all.push_back({w.events[i], i, (int)w.events.size()});
    }
    return all;
}

Window read(const std::string& text) {
    Window w;
    std::vector<int> order;                   // colours of all intervals in the order in which they begin
    size_t ended = 0, k = 0;
    for (; text.at(k) != '['; k++) { w.left.push_back(text[k] - 'A'); order.push_back(text[k] - 'A'); }
    for (k++; text.at(k) != ']'; k++) {
        if (isupper(text[k])) { w.events.push_back(text[k] - 'A'); order.push_back(text[k] - 'A'); continue; }
        if (ended >= order.size() || order[ended] != text[k] - 'a') throw std::runtime_error(text + ": the oldest interval must end first");
        w.events.push_back(END); ended++;
    }
    for (k++; k < text.size(); k++, ended++)
        if (ended >= order.size() || order[ended] != text[k] - 'a') throw std::runtime_error(text + ": wrong right side");
    if (ended != order.size()) throw std::runtime_error(text + ": wrong right side");
    return w;
}

Window mirror(const Window& w) {
    Window m;
    std::vector<Interval> all = intervals(w);
    int size = w.events.size();
    for (int i = all.size() - 1; i >= 0; i--) if (all[i].end == size) m.left.push_back(all[i].colour);
    m.events.resize(size, END);               // where an interval began, its mirror image ends
    for (auto& x : all) if (x.end < size) m.events[size - 1 - x.end] = x.colour;
    return m;
}

// The same list of numbers for all windows that differ only in the names of the colours
std::vector<int> plain(const Window& w) {
    std::map<int, int> name;
    std::vector<int> out{(int)w.left.size()};
    for (int c : w.left) name.emplace(c, name.size());
    for (int e : w.events) out.push_back(e == END ? END : name.emplace(e, name.size()).first->second);
    return out;
}

// Does the board contain the window (given by its plain form and that of its mirror image)?
bool contains(const Window& board, const std::vector<int>& window, const std::vector<int>& mirrored) {
    std::vector<Interval> all = intervals(board);
    int length = window.size() - 1;
    for (int from = 0; from + length <= (int)board.events.size(); from++) {
        Window part;
        for (auto& x : all) if (x.begin < from && x.end >= from) part.left.push_back(x.colour);
        part.events.assign(board.events.begin() + from, board.events.begin() + from + length);
        std::vector<int> p = plain(part);
        if (p == window || p == mirrored) return true;
    }
    return false;
}

int main(int argc, char** argv) try {
    if (argc < 2) { std::cerr << "usage: check_proof FILE [--show]\n"; return 2; }
    std::ifstream file(argv[1]);
    bool show = argc > 2 && std::string(argv[2]) == "--show", empty_board = false;
    int w, C;
    std::string line;
    if (!std::getline(file, line) || !(std::istringstream(line) >> w >> C)) throw std::runtime_error("the first line must be: w C");
    std::vector<std::vector<int>> known, known_mirrored;      // the windows of the lines so far
    while (std::getline(file, line)) {
        std::istringstream in(line);
        int number;
        std::string text, text_with_z, word;
        if (!(in >> number >> text >> text_with_z) || number != (int)known.size() + 1) throw std::runtime_error("not a line of a proof, or a wrong number: " + line);
        auto wrong = [&](const std::string& why) { throw std::runtime_error("line " + std::to_string(number) + ": " + why); };
        std::map<int, int> answer;            // colour of Z -> number of an earlier line
        while (in >> word) {
            size_t colon = word.find(':');
            if (colon == std::string::npos) wrong("cannot read " + word);
            std::string colour = word.substr(0, colon);
            if (colour != "new" && (colour.size() != 1 || !isupper(colour[0]))) wrong("cannot read " + word);
            answer[colour == "new" ? NEW : colour[0] - 'A'] = std::stoi(word.substr(colon + 1));
        }
        Window before = read(text), after = read(text_with_z);

        // Z begins and ends between the brackets, and nothing else has changed
        std::vector<Interval> all = intervals(after);
        int size = after.events.size(), count = 0;
        Interval z{};
        for (auto& x : all) if (x.colour == Z) { z = x; count++; }
        if (count != 1 || z.begin < 0 || z.end == size) wrong("Z must begin and end between the brackets");
        Window without = after;
        without.events.erase(without.events.begin() + z.end);
        without.events.erase(without.events.begin() + z.begin);
        if (without.left != before.left || without.events != before.events) wrong("something else than Z has changed");

        // no clique is larger than w: count the open intervals before and after every event
        int open = after.left.size(), largest = open;
        for (int e : after.events) { open += e == END ? -1 : 1; largest = std::max(largest, open); }
        if (largest > w) wrong("a clique is too large");

        // the colours that the Algorithm can give: the ones that Z does not meet
        std::set<int> used, free;
        for (auto& x : all) if (x.colour != Z) used.insert(x.colour);
        free = used;
        for (auto& x : all) if (x.colour != Z && x.begin < z.end && z.begin < x.end) free.erase(x.colour);
        if ((int)used.size() > C - 1) wrong("more colours than the Algorithm has");
        if ((int)used.size() < C - 1) free.insert(NEW);
        std::set<int> answered;
        for (auto& a : answer) answered.insert(a.first);
        if (answered != free) wrong("the answers are not exactly the colours that the Algorithm can give");

        // every answer leads to a window of an earlier line
        for (auto& [colour, earlier] : answer) {
            if (earlier < 1 || earlier >= number) wrong("an answer must point to an earlier line");
            Window board = after;
            std::replace(board.events.begin(), board.events.end(), Z, colour);
            if (!contains(board, known[earlier - 1], known_mirrored[earlier - 1])) wrong("the board does not contain the window of line " + std::to_string(earlier));
        }
        known.push_back(plain(before));
        known_mirrored.push_back(plain(mirror(before)));
        empty_board = before.left.empty() && before.events.empty();
        if (show) std::cout << line << "\n";
    }
    if (!empty_board) throw std::runtime_error("the empty board is not the last line");
    std::cout << argv[1] << ": correct. Builder forces " << C << " colours with cliques of " << w << ", " << known.size() << " windows\n";
} catch (std::exception& e) { std::cerr << argv[1] << ": WRONG. " << e.what() << "\n"; return 1; }
