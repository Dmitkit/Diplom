// Линейный cross-only byte-shuffle + пер-расстоянная нормировка (как stride_norm.py).
// Повтор на абсолютном расстоянии D поддерживает каждый stride s, делящий D.
// score[s] = votes[s] / OPP[s]; OPP — геометрия сэмпла (константа).
// Oracle = per-page минимум по всем stride (0..32), с запоминанием победителя.
#include <lz4.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

constexpr std::size_t PAGE = 4096;
constexpr int MIN_S = 2;
constexpr int MAX_S = 32;
const int OFFSETS[3] = {1024, 2048, 3072};
constexpr int REGION = 64;
double g_min_score = 0.10;

// --- константы геометрии (считаются один раз) ---
std::vector<int> POSITIONS;
std::vector<std::vector<int>> TAB;   // TAB[D] = s, делящие D
std::vector<std::uint64_t> OPP;      // OPP[s] = число пар позиций с D % s == 0

void init_geometry() {
    for (int off : OFFSETS) {
        for (int i = 0; i < REGION - 3; ++i) {
            POSITIONS.push_back(off + i);
        }
    }
    const int max_d = POSITIONS.back() - POSITIONS.front();
    TAB.resize(max_d + 1);
    for (int d = MIN_S; d <= max_d; ++d) {
        for (int s = MIN_S; s <= MAX_S; ++s) {
            if (d % s == 0) TAB[d].push_back(s);
        }
    }
    OPP.assign(MAX_S + 1, 0);
    for (std::size_t i = 0; i < POSITIONS.size(); ++i) {
        for (std::size_t j = i + 1; j < POSITIONS.size(); ++j) {
            const int d = POSITIONS[j] - POSITIONS[i];
            for (int s : TAB[d]) ++OPP[s];
        }
    }
}

std::uint32_t read4(const char* p) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(p[0])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[3])) << 24);
}

int decide_stride(const char* page, std::size_t size) {
    if (size < PAGE) return 0;   // неполный хвост: без преобразования

    std::vector<std::pair<std::uint32_t, int>> grams;
    grams.reserve(POSITIONS.size());
    for (int pos : POSITIONS) {
        grams.emplace_back(read4(page + pos), pos);
    }
    std::sort(grams.begin(), grams.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::uint64_t votes[MAX_S + 1] = {0};
    std::size_t i = 0;
    while (i < grams.size()) {
        std::size_t j = i + 1;
        while (j < grams.size() && grams[j].first == grams[i].first) ++j;
        for (std::size_t a = i; a < j; ++a) {
            for (std::size_t b = a + 1; b < j; ++b) {
                const int d = std::abs(grams[a].second - grams[b].second);
                for (int s : TAB[d]) ++votes[s];
            }
        }
        i = j;
    }

    int best = 0;
    double best_score = 0.0;
    for (int s = MIN_S; s <= MAX_S; ++s) {
        if (OPP[s] == 0) continue;
        const double score = static_cast<double>(votes[s]) / static_cast<double>(OPP[s]);
        if (score > best_score) { best_score = score; best = s; }
    }
    if (best == 0 || best_score < g_min_score) return 0;
    return best;
}

std::vector<char> shuffle(const char* page, std::size_t size, int s) {
    std::vector<char> out;
    out.reserve(size);
    for (int lane = 0; lane < s; ++lane) {
        for (std::size_t i = lane; i < size; i += s) out.push_back(page[i]);
    }
    return out;
}

std::string counts_str(const std::uint64_t* cnt) {
    std::ostringstream os;
    bool first = true;
    for (int s = 0; s <= MAX_S; ++s) {
        if (cnt[s] == 0) continue;
        if (!first) os << ", ";
        first = false;
        os << (s ? "s" + std::to_string(s) : "none") << "=" << cnt[s];
    }
    return os.str();
}

bool benchmark_file(const fs::path& file, std::ostream& report) {
    const std::uint64_t input = fs::file_size(file);
    std::ifstream in(file, std::ios::binary);
    if (!in) { std::cerr << "Cannot open " << file << "\n"; return false; }

    const int cap = LZ4_compressBound(static_cast<int>(PAGE));
    std::vector<char> page(PAGE), comp(cap);
    std::uint64_t pages = 0, base_b = 0, alg_b = 0, or_b = 0;
    std::uint64_t chosen[MAX_S + 1] = {0}, or_chosen[MAX_S + 1] = {0};

    while (in) {
        in.read(page.data(), PAGE);
        const std::size_t n = static_cast<std::size_t>(in.gcount());
        if (n == 0) break;
        ++pages;

        const int base = LZ4_compress_default(page.data(), comp.data(), (int)n, cap);
        if (base <= 0) return false;
        base_b += base;

        const int s = decide_stride(page.data(), n);
        ++chosen[s];
        if (s == 0) {
            alg_b += base;
        } else {
            const auto t = shuffle(page.data(), n, s);
            const int c = LZ4_compress_default(t.data(), comp.data(), (int)n, cap);
            if (c <= 0) return false;
            alg_b += c;
        }

        int best = base, best_s = 0;
        for (int t = MIN_S; t <= MAX_S; ++t) {
            const auto sh = shuffle(page.data(), n, t);
            const int c = LZ4_compress_default(sh.data(), comp.data(), (int)n, cap);
            if (c <= 0) return false;
            if (c < best) { best = c; best_s = t; }
        }
        or_b += best;
        ++or_chosen[best_s];
    }

    auto eff = [&](std::uint64_t c) {
        return 100.0 * (static_cast<double>(input) - static_cast<double>(c)) /
               static_cast<double>(input);
    };
    report << "\n## File: `" << file.string() << "`\n\n"
           << "- Pages: " << pages << "\n"
           << "- Input bytes: " << input << "\n\n"
           << "| Strategy | Compressed bytes | Efficiency |\n|---|---:|---:|\n"
           << "| LZ4 default | " << base_b << " | " << std::fixed << std::setprecision(2) << eff(base_b) << "% |\n"
           << "| algorithm | " << alg_b << " | " << eff(alg_b) << "% |\n"
           << "| oracle | " << or_b << " | " << eff(or_b) << "% |\n\n"
           << "- Chosen counts: " << counts_str(chosen) << "\n"
           << "- Oracle chosen counts: " << counts_str(or_chosen) << "\n";
    report.flush();
    std::cout << "Processed " << file << ": " << pages << " pages; base " << base_b
              << "; alg " << alg_b << "; oracle " << or_b << "\n";
    return true;
}

int main(int argc, char* argv[]) {
    if (argc < 3) { std::cerr << "Usage: " << argv[0] << " out.md file...\n"; return 1; }
    if (const char* v = std::getenv("ADAPT_MIN_SCORE")) g_min_score = std::atof(v);
    init_geometry();
    std::ofstream report(argv[1]);
    report << "# Cross-only shuffle + per-distance normalization\n";
    for (int i = 2; i < argc; ++i) {
        if (!benchmark_file(argv[i], report)) return 1;
    }
    return 0;
}
