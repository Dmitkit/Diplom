#include <lz4.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

constexpr std::size_t PAGE_SIZE = 4096;
constexpr int MIN_STRIDE = 2;
constexpr int MAX_STRIDE = 32;
constexpr int REGION_COUNT = 3;

// Фиксированные участки: смещения 1024, 2048, 3072.
// Размер участка по умолчанию 64 байта (настраивается ADAPT_REGION_SIZE).
std::size_t g_region_offsets[REGION_COUNT] = {1024, 2048, 3072};
std::size_t g_region_size = 64;

// Порог по нормированной оценке: votes[d] / total_possible_pairs.
// Значение по умолчанию выставляется в main в зависимости от режима.
double g_min_score = 0.010;

// false = пары только внутри участков;
// true  = пары внутри участков и между участками.
bool g_cross = false;

// true = не считать Oracle (только выбранный stride), для чистых замеров.
bool g_no_oracle = false;

// --- Новое решение: текстовый гейт + энтропийный guard + структурный поиск ---
// true = старое поведение (только repeat-голосование), для воспроизведения.
bool g_legacy = false;
// Порог guard: repeat-кандидат принимается только если dH >= guard_tau.
double g_guard_tau = 0.2;
// Окно для guard (collision-оценка, дёшево).
std::size_t g_guard_win = 512;
// Порог структурного поиска: dH >= struct_tau.
double g_struct_tau = 0.5;
// Структурный поиск по dH выключен по умолчанию (энтропия != выигрыш LZ4);
// включается ADAPT_STRUCT=1.
bool g_struct_enable = false;
// Доля печатных ASCII-байтов в сэмпле, выше которой страница считается текстом.
double g_text_frac = 0.85;
// Окно для оценки dH (смещение и длина).
std::size_t g_win_off = 1024;
std::size_t g_win = 2048;

using Clock = std::chrono::steady_clock;

struct Gram {
    std::uint32_t key;
    std::uint16_t pos;
    std::uint8_t region;
};

// Обратимое преобразование страницы: стабильный деинтерливинг
// по индексу по модулю stride (byte shuffle).
std::vector<char> apply_stride(
    const char* input,
    std::size_t size,
    int stride
) {
    std::vector<char> output;
    output.reserve(size);

    for (int lane = 0; lane < stride; ++lane) {
        for (std::size_t i = static_cast<std::size_t>(lane);
             i < size;
             i += static_cast<std::size_t>(stride)) {

            output.push_back(input[i]);
        }
    }

    return output;
}

std::string markdown_escape(const std::string& value) {
    std::string result;
    result.reserve(value.size());

    for (char c : value) {
        if (c == '|' || c == '\\') {
            result.push_back('\\');
        }

        if (c == '\n' || c == '\r') {
            result.push_back(' ');
        } else {
            result.push_back(c);
        }
    }

    return result;
}

std::uint32_t read4(const char* p) {
    return static_cast<std::uint32_t>(
               static_cast<unsigned char>(p[0])) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[1])) << 8) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[2])) << 16) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[3])) << 24);
}

std::uint64_t elapsed_ns(Clock::time_point start) {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            Clock::now() - start
        ).count()
    );
}

std::uint64_t pair_count(std::uint64_t n) {
    return n < 2 ? 0 : n * (n - 1) / 2;
}

// --- Энтропийные оценки и текстовый гейт (дешёвые, без сжатия) ---

// Таблица log2 для целых Counts (0..4096), чтобы не вызывать log2 на каждый байт.
const double* log2_table() {
    static double tab[4097];
    static bool init = false;
    if (!init) {
        tab[0] = 0.0;
        for (int i = 1; i <= 4096; ++i) {
            tab[i] = std::log2(static_cast<double>(i));
        }
        init = true;
    }
    return tab;
}

double entropy_touched(
    const std::uint32_t* cnt,
    const unsigned char* touched,
    int nt,
    std::uint32_t total
) {
    const double* lg = log2_table();
    double sum_c_log_c = 0.0;
    for (int t = 0; t < nt; ++t) {
        const std::uint32_t c = cnt[touched[t]];
        if (c) {
            sum_c_log_c += static_cast<double>(c) * lg[c];
        }
    }
    // H = log2(total) - sum(c*log2(c))/total
    double h = lg[total] -
               sum_c_log_c / static_cast<double>(total);
    // Поправка Миллера-Мэдоу на смещение оценки энтропии при малой выборке.
    if (total > 0) {
        h += static_cast<double>(nt - 1) /
             (2.0 * static_cast<double>(total) * 0.6931471805599453);
    }
    return h;
}

// Снижение order-0 энтропии при раскладке окна по полосам stride:
// dH = H_raw - sum_l (n_l / win) * H(lane). Чем больше, тем полезнее shuffle.
double dh_window(
    const char* page,
    std::size_t size,
    int stride,
    std::size_t off,
    std::size_t win
) {
    if (off >= size) {
        return 0.0;
    }
    if (off + win > size) {
        win = size - off;
    }
    if (win < static_cast<std::size_t>(stride) * 2) {
        return 0.0;
    }

    std::uint32_t cnt[256] = {0};
    unsigned char touched[256];
    int nt = 0;

    for (std::size_t i = 0; i < win; ++i) {
        const unsigned char b =
            static_cast<unsigned char>(page[off + i]);
        if (cnt[b]++ == 0) {
            touched[nt++] = b;
        }
    }
    const double h_raw =
        entropy_touched(cnt, touched, nt, static_cast<std::uint32_t>(win));
    for (int t = 0; t < nt; ++t) {
        cnt[touched[t]] = 0;
    }

    double h_lane = 0.0;
    for (int l = 0; l < stride; ++l) {
        std::uint32_t n = 0;
        int ln = 0;
        for (std::size_t i = static_cast<std::size_t>(l);
             i < win;
             i += static_cast<std::size_t>(stride)) {
            const unsigned char b =
                static_cast<unsigned char>(page[off + i]);
            if (cnt[b]++ == 0) {
                touched[ln++] = b;
            }
            ++n;
        }
        if (n) {
            h_lane += (static_cast<double>(n) / static_cast<double>(win)) *
                      entropy_touched(cnt, touched, ln, n);
        }
        for (int t = 0; t < ln; ++t) {
            cnt[touched[t]] = 0;
        }
    }

    return h_raw - h_lane;
}

// Снижение collision-вероятности (индекс Симпсона) при раскладке по полосам:
// cheap-аналог dH без логарифмов. raw = sum c(c-1)/(n(n-1)); lane - то же по полосам.
double collision_reduction(
    const char* page,
    std::size_t size,
    int stride,
    std::size_t off,
    std::size_t win
) {
    if (off >= size) {
        return 0.0;
    }
    if (off + win > size) {
        win = size - off;
    }
    if (win < static_cast<std::size_t>(stride) * 2 || win < 2) {
        return 0.0;
    }

    std::uint32_t cnt[256] = {0};
    unsigned char touched[256];
    int nt = 0;

    for (std::size_t i = 0; i < win; ++i) {
        const unsigned char b =
            static_cast<unsigned char>(page[off + i]);
        if (cnt[b]++ == 0) {
            touched[nt++] = b;
        }
    }
    double raw = 0.0;
    for (int t = 0; t < nt; ++t) {
        const double c = static_cast<double>(cnt[touched[t]]);
        raw += c * (c - 1.0);
    }
    raw /= static_cast<double>(win) * static_cast<double>(win - 1);
    for (int t = 0; t < nt; ++t) {
        cnt[touched[t]] = 0;
    }

    double lane = 0.0;
    for (int l = 0; l < stride; ++l) {
        std::uint32_t n = 0;
        int ln = 0;
        for (std::size_t i = static_cast<std::size_t>(l);
             i < win;
             i += static_cast<std::size_t>(stride)) {
            const unsigned char b =
                static_cast<unsigned char>(page[off + i]);
            if (cnt[b]++ == 0) {
                touched[ln++] = b;
            }
            ++n;
        }
        if (n > 1) {
            double s = 0.0;
            for (int t = 0; t < ln; ++t) {
                const double c = static_cast<double>(cnt[touched[t]]);
                s += c * (c - 1.0);
            }
            s /= static_cast<double>(n) * static_cast<double>(n - 1);
            lane += (static_cast<double>(n) / static_cast<double>(win)) * s;
        }
        for (int t = 0; t < ln; ++t) {
            cnt[touched[t]] = 0;
        }
    }

    return raw - lane;
}

// Дешёвый гейт: страница считается текстом, если доля печатных ASCII
// (плюс \t \n \r) в равномерном сэмпле >= g_text_frac.
bool looks_text(const char* page, std::size_t size) {
    std::size_t n = 0;
    std::size_t printable = 0;
    for (std::size_t i = 0; i < size; i += 16) {
        const unsigned char b = static_cast<unsigned char>(page[i]);
        ++n;
        if ((b >= 0x20 && b <= 0x7E) || b == 9 || b == 10 || b == 13) {
            ++printable;
        }
    }
    return n > 0 &&
           (static_cast<double>(printable) / static_cast<double>(n)) >=
               g_text_frac;
}

// Старое решение: только нормированное голосование повторов 4-граммов.
int decide_repeat(
    const char* page,
    std::size_t size,
    double& best_score
) {
    best_score = 0.0;

    std::vector<Gram> grams;
    grams.reserve(
        REGION_COUNT *
        (g_region_size > 3 ? g_region_size - 3 : 0)
    );

    std::uint64_t per_region[REGION_COUNT] = {0};
    std::uint32_t votes[MAX_STRIDE + 1] = {0};

    for (int r = 0; r < REGION_COUNT; ++r) {
        const std::size_t offset = g_region_offsets[r];

        if (offset + g_region_size > size) {
            continue;
        }

        const std::size_t count = g_region_size - 3;

        for (std::size_t i = 0; i < count; ++i) {
            grams.push_back({
                read4(page + offset + i),
                static_cast<std::uint16_t>(i),
                static_cast<std::uint8_t>(r)
            });

            ++per_region[r];
        }
    }

    std::uint64_t possible = 0;

    if (g_cross) {
        possible = pair_count(
            static_cast<std::uint64_t>(grams.size())
        );
    } else {
        for (int r = 0; r < REGION_COUNT; ++r) {
            possible += pair_count(per_region[r]);
        }
    }

    if (possible == 0) {
        return 0;
    }

    std::sort(
        grams.begin(),
        grams.end(),
        [](const Gram& a, const Gram& b) {
            return a.key < b.key;
        }
    );

    std::size_t i = 0;

    while (i < grams.size()) {
        std::size_t j = i + 1;

        while (j < grams.size() &&
               grams[j].key == grams[i].key) {
            ++j;
        }

        for (std::size_t a = i; a < j; ++a) {
            for (std::size_t b = a + 1; b < j; ++b) {
                if (!g_cross &&
                    grams[a].region != grams[b].region) {
                    continue;
                }

                const std::size_t d =
                    grams[a].pos > grams[b].pos
                        ? grams[a].pos - grams[b].pos
                        : grams[b].pos - grams[a].pos;

                if (d >= static_cast<std::size_t>(MIN_STRIDE) &&
                    d <= static_cast<std::size_t>(MAX_STRIDE)) {
                    ++votes[d];
                }
            }
        }

        i = j;
    }

    int best = 0;

    for (int d = MIN_STRIDE; d <= MAX_STRIDE; ++d) {
        const double score =
            static_cast<double>(votes[d]) /
            static_cast<double>(possible);

        if (score > best_score) {
            best_score = score;
            best = d;
        }
    }

    if (best == 0 || best_score < g_min_score) {
        best_score = 0.0;
        return 0;
    }

    return best;
}

// Новое решение: текстовый гейт + repeat-кандидат с энтропийным guard
// + структурный поиск по dH для бинарных страниц.
int decide_stride(
    const char* page,
    std::size_t size,
    double& best_score
) {
    best_score = 0.0;

    if (g_legacy) {
        return decide_repeat(page, size, best_score);
    }

    // Дешёвый гейт: текст не структурирован по байтовым полосам -> без преобразования.
    if (looks_text(page, size)) {
        return 0;
    }

    // Бинарная страница: сначала repeat-кандидат, проверенный энтропией.
    double repeat_score = 0.0;
    const int rep = decide_repeat(page, size, repeat_score);
    if (rep != 0) {
        const double dh =
            dh_window(page, size, rep, g_win_off, g_guard_win);
        if (dh >= g_guard_tau) {
            best_score = repeat_score;
            return rep;
        }
    }

    // Структурный поиск: несколько кандидатов, argmax dH (опционально).
    if (g_struct_enable) {
        static const int candidates[] = {2, 4, 8, 16, 24, 28, 32};
        int best_s = 0;
        double best_dh = 0.0;
        for (int s : candidates) {
            const double dh = dh_window(page, size, s, g_win_off, g_win);
            if (dh > best_dh) {
                best_dh = dh;
                best_s = s;
            }
        }
        if (best_s != 0 && best_dh >= g_struct_tau) {
            best_score = best_dh;
            return best_s;
        }
    }

    return 0;
}

struct Strategy {
    std::uint64_t compressed = 0;
    std::uint64_t decision_ns = 0;
    std::uint64_t transform_ns = 0;
    std::uint64_t compress_ns = 0;
    std::uint64_t chosen[MAX_STRIDE + 1] = {0};
    std::uint64_t transform_pages = 0;
    double score_sum = 0.0;
    double score_max = 0.0;
};

double gain_over_uncompressed(
    std::uint64_t input_bytes,
    std::uint64_t compressed_bytes
) {
    if (input_bytes == 0) {
        return 0.0;
    }

    return 100.0 *
           (static_cast<double>(input_bytes) -
            static_cast<double>(compressed_bytes)) /
           static_cast<double>(input_bytes);
}

double gain_vs_baseline(
    std::uint64_t baseline_bytes,
    std::uint64_t compressed_bytes
) {
    if (baseline_bytes == 0) {
        return 0.0;
    }

    return 100.0 *
           (static_cast<double>(baseline_bytes) -
            static_cast<double>(compressed_bytes)) /
           static_cast<double>(baseline_bytes);
}

double throughput_mib_s(
    std::uint64_t input_bytes,
    std::uint64_t total_ns
) {
    if (total_ns == 0) {
        return 0.0;
    }

    return (static_cast<double>(input_bytes) /
            (1024.0 * 1024.0)) /
           (static_cast<double>(total_ns) / 1.0e9);
}

void write_row(
    std::ofstream& report,
    const std::string& label,
    std::uint64_t input_bytes,
    std::uint64_t baseline_bytes,
    std::uint64_t compressed_bytes,
    std::uint64_t decision_ns,
    std::uint64_t transform_ns,
    std::uint64_t compress_ns,
    bool has_timing = true
) {
    const double gain =
        gain_over_uncompressed(input_bytes, compressed_bytes);

    const double vs_baseline =
        gain_vs_baseline(baseline_bytes, compressed_bytes);

    report
        << "| " << label
        << " | " << compressed_bytes
        << " | " << std::fixed << std::setprecision(2)
        << gain << "%"
        << " | "
        << (compressed_bytes == baseline_bytes
                ? std::string("—")
                : (vs_baseline >= 0.0 ? "+" : "") +
                      [&] {
                          std::ostringstream s;
                          s << std::fixed << std::setprecision(2)
                            << vs_baseline;
                          return s.str();
                      }() + "%");

    if (!has_timing) {
        report << " | — | — | — | — | — |\n";
        return;
    }

    const std::uint64_t total_ns =
        decision_ns + transform_ns + compress_ns;

    report
        << " | " << std::fixed << std::setprecision(2)
        << static_cast<double>(decision_ns) / 1.0e6
        << " | " << static_cast<double>(transform_ns) / 1.0e6
        << " | " << static_cast<double>(compress_ns) / 1.0e6
        << " | " << static_cast<double>(total_ns) / 1.0e6
        << " | " << std::setprecision(2)
        << throughput_mib_s(input_bytes, total_ns)
        << " |\n";
}

std::string top_distribution(
    const std::uint64_t chosen[MAX_STRIDE + 1],
    std::uint64_t pages
) {
    std::vector<std::pair<std::uint64_t, int>> items;

    for (int i = 0; i <= MAX_STRIDE; ++i) {
        if (chosen[i] > 0) {
            items.push_back({chosen[i], i});
        }
    }

    std::sort(
        items.begin(),
        items.end(),
        [](const auto& a, const auto& b) {
            return a.first > b.first;
        }
    );

    std::ostringstream out;
    out << std::fixed << std::setprecision(1);

    const std::size_t shown =
        std::min<std::size_t>(items.size(), 6);

    for (std::size_t i = 0; i < shown; ++i) {
        if (i > 0) {
            out << ", ";
        }

        out << (items[i].second == 0
                    ? std::string("none")
                    : "s" + std::to_string(items[i].second));

        out << " "
            << 100.0 * static_cast<double>(items[i].first) /
                   static_cast<double>(pages)
            << "%";
    }

    if (items.size() > shown) {
        out << ", …";
    }

    return out.str();
}

struct GlobalTotals {
    std::uint64_t input = 0;
    std::uint64_t pages = 0;
    std::uint64_t baseline = 0;
    std::uint64_t oracle = 0;
    std::uint64_t baseline_ns = 0;
    Strategy alg;
};

GlobalTotals g_totals;

bool benchmark_file(
    const fs::path& file,
    std::ofstream& report
) {
    std::ifstream input(file, std::ios::binary);

    if (!input) {
        std::cerr << "Cannot open input file: "
                  << file << '\n';
        return false;
    }

    std::vector<char> page(PAGE_SIZE);

    const int max_compressed_size =
        LZ4_compressBound(static_cast<int>(PAGE_SIZE));

    std::vector<char> compressed(
        static_cast<std::size_t>(max_compressed_size)
    );

    std::uint64_t pages = 0;
    std::uint64_t input_bytes = 0;
    std::uint64_t baseline_bytes = 0;
    std::uint64_t oracle_bytes = 0;
    std::uint64_t baseline_ns = 0;

    Strategy alg;

    std::vector<int> sizes(MAX_STRIDE + 1, 0);
    std::vector<std::uint64_t> page_transform_ns(
        MAX_STRIDE + 1, 0
    );
    std::vector<std::uint64_t> page_compress_ns(
        MAX_STRIDE + 1, 0
    );

    while (input) {
        input.read(
            page.data(),
            static_cast<std::streamsize>(PAGE_SIZE)
        );

        const std::size_t bytes_read =
            static_cast<std::size_t>(input.gcount());

        if (bytes_read == 0) {
            break;
        }

        ++pages;
        input_bytes += bytes_read;

        double best_score = 0.0;

        const auto decision_start = Clock::now();

        const int chosen = decide_stride(
            page.data(),
            bytes_read,
            best_score
        );

        alg.decision_ns += elapsed_ns(decision_start);
        alg.score_sum += best_score;
        alg.score_max = std::max(alg.score_max, best_score);

        if (chosen != 0) {
            ++alg.transform_pages;
        }

        const auto baseline_start = Clock::now();

        const int baseline_size = LZ4_compress_default(
            page.data(),
            compressed.data(),
            static_cast<int>(bytes_read),
            max_compressed_size
        );

        const std::uint64_t baseline_page_ns =
            elapsed_ns(baseline_start);

        baseline_ns += baseline_page_ns;

        if (baseline_size <= 0) {
            std::cerr << "LZ4 baseline compression failed: "
                      << file << ", page " << pages << '\n';
            return false;
        }

        baseline_bytes +=
            static_cast<std::uint64_t>(baseline_size);

        sizes[0] = baseline_size;

        int best_size = baseline_size;

        if (!g_no_oracle) {
            for (int stride = MIN_STRIDE;
                 stride <= MAX_STRIDE;
                 ++stride) {

                const auto transform_start = Clock::now();

                std::vector<char> transformed = apply_stride(
                    page.data(),
                    bytes_read,
                    stride
                );

                page_transform_ns[stride] =
                    elapsed_ns(transform_start);

                const auto compress_start = Clock::now();

                const int compressed_size = LZ4_compress_default(
                    transformed.data(),
                    compressed.data(),
                    static_cast<int>(bytes_read),
                    max_compressed_size
                );

                page_compress_ns[stride] =
                    elapsed_ns(compress_start);

                if (compressed_size <= 0) {
                    std::cerr << "LZ4 compression failed: "
                              << file << ", page " << pages
                              << ", stride " << stride << '\n';
                    return false;
                }

                sizes[stride] = compressed_size;

                if (compressed_size < best_size) {
                    best_size = compressed_size;
                }
            }

            oracle_bytes += static_cast<std::uint64_t>(best_size);

            alg.compressed +=
                static_cast<std::uint64_t>(sizes[chosen]);

            if (chosen == 0) {
                alg.compress_ns += baseline_page_ns;
            } else {
                alg.transform_ns += page_transform_ns[chosen];
                alg.compress_ns += page_compress_ns[chosen];
            }
        } else {
            if (chosen == 0) {
                alg.compressed +=
                    static_cast<std::uint64_t>(baseline_size);
                alg.compress_ns += baseline_page_ns;
            } else {
                const auto transform_start = Clock::now();

                std::vector<char> transformed = apply_stride(
                    page.data(),
                    bytes_read,
                    chosen
                );

                const std::uint64_t transform_page_ns =
                    elapsed_ns(transform_start);

                const auto compress_start = Clock::now();

                const int chosen_size = LZ4_compress_default(
                    transformed.data(),
                    compressed.data(),
                    static_cast<int>(bytes_read),
                    max_compressed_size
                );

                const std::uint64_t compress_page_ns =
                    elapsed_ns(compress_start);

                if (chosen_size <= 0) {
                    std::cerr << "LZ4 compression failed: "
                              << file << ", page " << pages
                              << ", stride " << chosen << '\n';
                    return false;
                }

                alg.compressed +=
                    static_cast<std::uint64_t>(chosen_size);
                alg.transform_ns += transform_page_ns;
                alg.compress_ns += compress_page_ns;
            }
        }

        ++alg.chosen[chosen];
    }

    if (pages == 0) {
        std::cerr << "Input file is empty: " << file << '\n';
        return false;
    }

    report
        << "\n## File: `"
        << markdown_escape(file.string())
        << "`\n\n";

    report << "- Pages: " << pages << "\n";
    report << "- Input bytes: " << input_bytes << "\n";
    report << "- Page size: 4096 bytes (4 KiB)\n";
    report << "- Regions: offsets";
    for (int r = 0; r < REGION_COUNT; ++r) {
        report << " " << g_region_offsets[r];
    }
    report << "; size " << g_region_size << " bytes\n";
    report << "- Mode: "
           << (g_cross
                   ? "within regions + between regions"
                   : "within regions only")
           << "\n";
    report
        << "- Score: votes[d] / total possible pairs; "
        << "threshold ≥ "
        << std::fixed << std::setprecision(4)
        << g_min_score
        << (g_no_oracle ? "; oracle skipped (timing mode)" : "")
        << "\n\n";

    report
        << "| Strategy | Compressed bytes | "
        << "(uncomp−comp)/uncomp | Gain vs baseline | "
        << "Decision (ms) | Transform (ms) | "
        << "Compression (ms) | Total (ms) | "
        << "Throughput (MiB/s) |\n";
    report << "|---|---:|---:|---:|---:|---:|---:|---:|---:|\n";

    write_row(report, "none (baseline)",
              input_bytes, baseline_bytes, baseline_bytes,
              0, 0, baseline_ns);

    write_row(report, "fixed-region stride",
              input_bytes, baseline_bytes, alg.compressed,
              alg.decision_ns, alg.transform_ns, alg.compress_ns);

    if (!g_no_oracle) {
        write_row(report, "oracle (per-page best)",
                  input_bytes, baseline_bytes, oracle_bytes,
                  0, 0, 0, false);
    }

    report
        << "\n- Chosen strides: "
        << top_distribution(alg.chosen, pages) << "\n";

    report
        << "- Pages with transform: "
        << std::fixed << std::setprecision(1)
        << 100.0 * static_cast<double>(alg.transform_pages) /
               static_cast<double>(pages)
        << "%\n";

    report
        << "- Mean best score: "
        << std::setprecision(5)
        << alg.score_sum / static_cast<double>(pages)
        << "; max: " << alg.score_max << "\n";

    report.flush();

    g_totals.input += input_bytes;
    g_totals.pages += pages;
    g_totals.baseline += baseline_bytes;
    g_totals.oracle += oracle_bytes;
    g_totals.baseline_ns += baseline_ns;
    g_totals.alg.compressed += alg.compressed;
    g_totals.alg.decision_ns += alg.decision_ns;
    g_totals.alg.transform_ns += alg.transform_ns;
    g_totals.alg.compress_ns += alg.compress_ns;
    g_totals.alg.transform_pages += alg.transform_pages;
    g_totals.alg.score_sum += alg.score_sum;
    g_totals.alg.score_max =
        std::max(g_totals.alg.score_max, alg.score_max);

    for (int i = 0; i <= MAX_STRIDE; ++i) {
        g_totals.alg.chosen[i] += alg.chosen[i];
    }

    std::cout
        << "Processed " << file
        << ": " << pages << " page(s); baseline "
        << baseline_bytes << " B; region "
        << alg.compressed << " B; oracle "
        << oracle_bytes << " B.\n";

    return true;
}

int main(int argc, char* argv[]) {
    if (const char* v = std::getenv("ADAPT_CROSS")) {
        g_cross = std::atoi(v) != 0;
    }

    // В cross-режиме знаменатель примерно втрое больше,
    // поэтому нормированные оценки ниже; порог тоже ниже.
    g_min_score = g_cross ? 0.005 : 0.010;

    if (const char* v = std::getenv("ADAPT_MIN_SCORE")) {
        g_min_score = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_REGION_SIZE")) {
        g_region_size = static_cast<std::size_t>(
            std::max(8, std::min(1024, std::atoi(v)))
        );
    }

    if (const char* v = std::getenv("ADAPT_NO_ORACLE")) {
        g_no_oracle = std::atoi(v) != 0;
    }

    if (const char* v = std::getenv("ADAPT_LEGACY")) {
        g_legacy = std::atoi(v) != 0;
    }

    if (const char* v = std::getenv("ADAPT_GUARD_TAU")) {
        g_guard_tau = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_STRUCT_TAU")) {
        g_struct_tau = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_STRUCT")) {
        g_struct_enable = std::atoi(v) != 0;
    }

    if (const char* v = std::getenv("ADAPT_TEXT_FRAC")) {
        g_text_frac = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_WIN")) {
        g_win = static_cast<std::size_t>(
            std::max(64, std::min(4096, std::atoi(v)))
        );
    }

    if (const char* v = std::getenv("ADAPT_GUARD_WIN")) {
        g_guard_win = static_cast<std::size_t>(
            std::max(64, std::min(4096, std::atoi(v)))
        );
    }

    if (argc < 3) {
        std::cerr
            << "Usage: " << argv[0]
            << " results.md input_file [input_file ...]\n";
        return 1;
    }

    const fs::path report_path(argv[1]);

    const bool report_exists = fs::exists(report_path);

    const bool report_nonempty =
        report_exists &&
        fs::file_size(report_path) > 0;

    std::ofstream report(report_path, std::ios::app);

    if (!report) {
        std::cerr << "Cannot open report file: "
                  << report_path << '\n';
        return 1;
    }

    if (!report_nonempty) {
        report
            << "# Fixed-region stride benchmark\n\n"
            << "The page is split into three fixed, "
            << "non-overlapping sample regions at offsets "
            << "1024, 2048, 3072. Repeated 4-grams inside "
            << "the regions vote for a stride; the vote count "
            << "is normalized by the total possible number "
            << "of pairs. The best stride is applied to the "
            << "whole page, then the page is compressed with "
            << "LZ4. The decision is repeated on every page "
            << "(no reuse across pages). Oracle is the "
            << "per-page minimum over all candidates.\n";
    }

    report << "\n---\n\n";

    report
        << "# Benchmark run: "
        << std::chrono::system_clock::to_time_t(
            std::chrono::system_clock::now()
        )
        << "\n";

    bool all_ok = true;

    for (int i = 2; i < argc; ++i) {
        if (!benchmark_file(argv[i], report)) {
            all_ok = false;
        }
    }

    if (g_totals.pages > 0) {
        report
            << "\n## Overall summary\n\n"
            << "| Strategy | Compressed bytes | "
            << "(uncomp−comp)/uncomp | Gain vs baseline | "
            << "Decision (ms) | Transform (ms) | "
            << "Compression (ms) | Total (ms) | "
            << "Throughput (MiB/s) |\n";
        report << "|---|---:|---:|---:|---:|---:|---:|---:|---:|\n";

        write_row(report, "none (baseline)",
                  g_totals.input, g_totals.baseline,
                  g_totals.baseline, 0, 0,
                  g_totals.baseline_ns);

        write_row(report, "fixed-region stride",
                  g_totals.input, g_totals.baseline,
                  g_totals.alg.compressed,
                  g_totals.alg.decision_ns,
                  g_totals.alg.transform_ns,
                  g_totals.alg.compress_ns);

        if (!g_no_oracle) {
            write_row(report, "oracle (per-page best)",
                      g_totals.input, g_totals.baseline,
                      g_totals.oracle, 0, 0, 0, false);
        }

        report.flush();

        std::cout
            << "\nOverall: " << g_totals.pages << " pages, "
            << g_totals.input << " bytes\n"
            << "  baseline " << g_totals.baseline
            << " B; region " << g_totals.alg.compressed
            << " B; oracle " << g_totals.oracle << " B\n";
    }

    return all_ok ? 0 : 2;
}