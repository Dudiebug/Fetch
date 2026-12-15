// A recording's style in figures (shared/clone/hsm_clone_figures.h), for any .hsmclone or .hsmpack, as the clone
// works them out when it loads. Tab-separated: a header line, then a line a file (and with --halves two more, the first and the
// second half of its play counted). tools/lab_compare.py runs this to hold a player's figures against their clone's; --summary
// prints, in place of the files' lines, how each figure spreads over the files given (10th to 90th percentile), to see which
// figures tell players apart before anything is tuned by them. The files hold a person's play: keep them, and what this prints
// of them, out of the repository.
// Usage: hsmfigures [--halves] [--summary] [--min-rows N] FILE...
// Build: $CXX -std=c++20 -O2 -Ishared -Ishared/protocol tools/hsmfigures.cpp -o hsmfigures
#include "clone/hsm_clone_figures.h"
#include "clone/hsm_clone_pack.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace hsm::clone;

static std::string Base(const std::string& path) {
    const size_t at = path.find_last_of("/\\");
    return at == std::string::npos ? path : path.substr(at + 1);
}
static bool Read(const std::string& path, Db& db) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> s((std::istreambuf_iterator<char>(f)), {});
    if (IsPack(s.data(), s.size())) {
        std::vector<uint8_t> raw;
        if (!Unpack(s.data(), s.size(), raw)) return false;
        s.swap(raw);
    }
    ExpandInPlace(s);
    return db.Load(s.data(), s.size());
}
static void Print(const std::string& file, const char* part, const StyleFigures& st) {
    std::printf("%s\t%s", file.c_str(), part);
    for (double v : st.Values()) std::printf("\t%.6g", v);
    std::printf("\n");
}
static double Quantile(const std::vector<double>& sorted, double q) {
    if (sorted.empty()) return 0;
    const double at = q * double(sorted.size() - 1);
    const size_t lo = size_t(at), hi = std::min(lo + 1, sorted.size() - 1);
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (at - double(lo));
}

int main(int argc, char** argv) {
    bool halves = false, summary = false;
    uint32_t minRows = 2000;   // --summary: a file with fewer rows counted (about 100 s) says too little of its player
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--halves") halves = true;
        else if (a == "--summary") summary = true;
        else if (a == "--min-rows" && i + 1 < argc) minRows = uint32_t(std::strtoul(argv[++i], nullptr, 10));
        else files.push_back(a);
    }
    if (files.empty()) { std::fprintf(stderr, "usage: hsmfigures [--halves] [--summary] [--min-rows N] FILE...\n"); return 2; }
    if (!summary) {
        std::printf("file\tpart");
        for (int k = 0; k < StyleFigures::kCount; ++k) std::printf("\t%s", StyleFigures::Name(k));
        std::printf("\n");
    }
    const size_t count = size_t(StyleFigures::kCount);
    std::vector<std::vector<double>> all(count), gap(count);
    int bad = 0, thin = 0, used = 0;
    for (const std::string& path : files) {
        Db db;
        if (!Read(path, db)) { std::fprintf(stderr, "%s: not a recording this reads\n", path.c_str()); ++bad; continue; }
        const Attacks moves(db);
        const FoeHistRows hist(db);
        const StyleFigures st = FiguresOf(db, moves, hist);
        const uint32_t mid = FigHalfRow(db);
        const StyleFigures a = FiguresOf(db, moves, hist, 0, mid), b = FiguresOf(db, moves, hist, mid);
        if (!summary) {
            Print(Base(path), "all", st);
            if (halves) { Print(Base(path), "first", a); Print(Base(path), "second", b); }
            continue;
        }
        if (st.rows < minRows) { ++thin; continue; }
        ++used;
        const auto v = st.Values(), va = a.Values(), vb = b.Values();
        for (size_t k = 0; k < v.size(); ++k) { all[k].push_back(v[k]); gap[k].push_back(std::fabs(va[k] - vb[k])); }
    }
    if (summary) {
        // "halves": the median, over the files, of how far a figure moves between the two halves of one player's own play. A
        // figure tells players apart only where its spread between players (p10 to p90) is well over that.
        std::printf("%d recordings with %u rows counted or more (%d with fewer left out, %d not read)\n", used, minRows, thin, bad);
        std::printf("%-20s %10s %10s %10s %10s %10s %10s\n", "figure", "p10", "p25", "p50", "p75", "p90", "halves");
        for (int k = 0; k < StyleFigures::kCount; ++k) {
            std::vector<double>& v = all[size_t(k)];
            std::vector<double>& g = gap[size_t(k)];
            std::sort(v.begin(), v.end()); std::sort(g.begin(), g.end());
            std::printf("%-20s %10.4g %10.4g %10.4g %10.4g %10.4g %10.4g\n", StyleFigures::Name(k), Quantile(v, .1), Quantile(v, .25), Quantile(v, .5),
                        Quantile(v, .75), Quantile(v, .9), Quantile(g, .5));
        }
    }
    return bad && bad == int(files.size()) ? 1 : 0;
}
