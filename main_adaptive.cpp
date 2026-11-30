#include <lz4.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

constexpr std::size_t PAGE_SIZE = 4096;
constexpr int MIN_STRIDE = 2;
constexpr int MAX_STRIDE = 32;

using Clock = std::chrono::steady_clock;

// Параметры эвристик. Решение принимается только по статистикам
// сырых байтов страницы; сжатие в решении не участвует.
constexpr int LAG_BYTE_SAMPLES = 3;
constexpr double LAG_BYTE_EXCESS = 0.5;

constexpr int LAG_GRAM_SAMPLES = 3;
constexpr int LAG_GRAM_MIN = 2;

// Число сэмплов на stride для shuffle-density пробы.
int g_shuffle_samples = 3;

// Сколько следующих страниц переиспользуют найденный stride
// (0 = решение на каждой странице).
int g_reuse_pages = 0;

// Простая repeat-эвристика: случайные куски страницы, расстояния
// между повторяющимися 4-граммами внутри кусков.
constexpr int SAMPLE_CHUNKS = 8;
constexpr std::size_t SAMPLE_CHUNK_SIZE = 64;
int g_sample_min_votes = 2;

// Пороги решающего правила (можно переопределить переменными
// окружения при экспериментах: ADAPT_MIN_RATE, ADAPT_REL, ADAPT_ABS).
double g_shuffle_min_rate = 0.02;
double g_shuffle_rel_margin = 1.25;
double g_shuffle_abs_margin = 0.01;

// Обратимое преобразование страницы: стабильный деинтерливинг
// по индексу по модулю stride (byte shuffle с размером элемента stride).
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

// Детерминированный генератор для выборки позиций.
struct Rng {
    std::uint64_t state;

    explicit Rng(std::uint64_t seed)
        : state(seed ? seed : 0x9E3779B97F4A7C15ull) {}

    std::uint64_t next() {
        std::uint64_t x = state;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        state = x;
        return x;
    }

    std::size_t below(std::size_t bound) {
        return static_cast<std::size_t>(next() % bound);
    }
};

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

// 4 байта, отстоящие друг от друга на stride.
std::uint32_t read4_stride(
    const char* p,
    std::size_t index,
    std::size_t stride
) {
    return static_cast<std::uint32_t>(
               static_cast<unsigned char>(p[index])) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[index + stride])) << 8) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[index + 2 * stride])) << 16) |
           (static_cast<std::uint32_t>(
                static_cast<unsigned char>(p[index + 3 * stride])) << 24);
}

// Эвристика 1: доля совпадающих байтов на расстоянии stride
// (идея "посмотреть, есть ли совпадения по индексам, кратным stride").
// Порог сравнивается со случайной вероятностью совпадения,
// оценённой по гистограмме байтов страницы.
int choose_lag_byte(
    const char* page,
    std::size_t size,
    std::uint64_t seed
) {
    if (size < static_cast<std::size_t>(MAX_STRIDE) + 8) {
        return 0;
    }

    std::size_t hist[256] = {0};

    for (std::size_t i = 0; i < size; ++i) {
        ++hist[static_cast<unsigned char>(page[i])];
    }

    double chance = 0.0;

    for (std::size_t b = 0; b < 256; ++b) {
        const double p =
            static_cast<double>(hist[b]) /
            static_cast<double>(size);

        chance += p * p;
    }

    Rng rng(seed);

    double best_rate = 0.0;
    int best_stride = 0;

    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        const std::size_t limit =
            size - static_cast<std::size_t>(stride);

        std::size_t matches = 0;

        for (int k = 0; k < LAG_BYTE_SAMPLES; ++k) {
            const std::size_t i = rng.below(limit);

            if (page[i] == page[i + stride]) {
                ++matches;
            }
        }

        const double rate =
            static_cast<double>(matches) /
            LAG_BYTE_SAMPLES;

        if (rate > best_rate) {
            best_rate = rate;
            best_stride = stride;
        }
    }

    if (best_rate - chance < LAG_BYTE_EXCESS) {
        return 0;
    }

    return best_stride;
}

// Эвристика 2: доля совпадающих 4-байтовых фрагментов
// на расстоянии stride (более сильный сигнал, чем одиночные байты).
int choose_lag_gram(
    const char* page,
    std::size_t size,
    std::uint64_t seed
) {
    if (size < static_cast<std::size_t>(MAX_STRIDE) + 8) {
        return 0;
    }

    Rng rng(seed);

    int best_matches = 0;
    int best_stride = 0;

    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        const std::size_t limit =
            size - 3 - static_cast<std::size_t>(stride);

        int matches = 0;

        for (int k = 0; k < LAG_GRAM_SAMPLES; ++k) {
            const std::size_t i = rng.below(limit);

            if (std::memcmp(
                    page + i,
                    page + i + stride,
                    4) == 0) {

                ++matches;
            }
        }

        if (matches > best_matches) {
            best_matches = matches;
            best_stride = stride;
        }
    }

    if (best_matches < LAG_GRAM_MIN) {
        return 0;
    }

    return best_stride;
}

// Проба "плотности повторов" 4-граммов после shuffle.
// Сэмплируем 4-граммы преобразованной страницы и считаем,
// какая доля из них уже встречалась в выборке.
struct ShuffleProbe {
    struct Entry {
        std::uint32_t key;
        std::uint32_t gen;
    };

    std::vector<Entry> table;
    std::uint32_t gen = 0;

    ShuffleProbe() : table(1u << 16, Entry{0, 0}) {}

    // Возвращает долю повторов в ppm (0..1e6).
    std::uint32_t run(
        const char* page,
        std::size_t size,
        int stride,
        std::size_t samples,
        Rng& rng
    ) {
        ++gen;

        if (gen == 0) {
            std::fill(table.begin(), table.end(), Entry{0, 0});
            ++gen;
        }

        std::size_t taken = 0;
        std::size_t repeats = 0;
        const int max_attempts =
            static_cast<int>(samples) * 10;
        int attempts = 0;

        while (taken < samples && attempts < max_attempts) {
            ++attempts;

            std::uint32_t key = 0;

            if (stride == 0) {
                if (size < 4) {
                    break;
                }

                const std::size_t i = rng.below(size - 3);
                key = read4(page + i);
            } else {
                const std::size_t s =
                    static_cast<std::size_t>(stride);

                if (size < 4 * s + 4) {
                    break;
                }

                const std::size_t lane = rng.below(s);

                const std::size_t lane_len =
                    (size - lane + s - 1) / s;

                if (lane_len < 4) {
                    continue;
                }

                const std::size_t k = rng.below(lane_len - 3);

                key = read4_stride(page, lane + k * s, s);
            }

            ++taken;

            const std::uint32_t index =
                (key * 2654435761u) >> 16;

            Entry& e = table[index];

            if (e.gen == gen && e.key == key) {
                ++repeats;
            } else {
                e.key = key;
                e.gen = gen;
            }
        }

        if (taken == 0) {
            return 0;
        }

        return static_cast<std::uint32_t>(
            static_cast<double>(repeats) /
            static_cast<double>(taken) * 1.0e6
        );
    }
};

// Эвристика 3: выбираем stride, при котором shuffle сильнее всего
// увеличивает плотность повторяющихся 4-граммов по сравнению
// с непреобразованной страницей.
int choose_shuffle(
    const char* page,
    std::size_t size,
    std::uint64_t seed,
    ShuffleProbe& probe
) {
    if (size < 8) {
        return 0;
    }

    Rng rng(seed);

    const double raw_rate =
        static_cast<double>(
            probe.run(page, size, 0, g_shuffle_samples, rng)
        ) / 1.0e6;

    double best_rate = 0.0;
    int best_stride = 0;

    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        const double rate =
            static_cast<double>(
                probe.run(
                    page,
                    size,
                    stride,
                    g_shuffle_samples,
                    rng
                )
            ) / 1.0e6;

        if (rate > best_rate) {
            best_rate = rate;
            best_stride = stride;
        }
    }

    if (best_stride == 0) {
        return 0;
    }

    if (best_rate < g_shuffle_min_rate) {
        return 0;
    }

    if (best_rate < raw_rate * g_shuffle_rel_margin) {
        return 0;
    }

    if (best_rate < raw_rate + g_shuffle_abs_margin) {
        return 0;
    }

    return best_stride;
}

// Простая repeat-эвристика: берём несколько небольших случайных
// кусков страницы, находим внутри кусков повторяющиеся 4-граммы
// и смотрим на расстояния между ними. Расстояние — кандидат
// в stride; побеждает самое частое. Полного перебора stride
// по всей странице нет.
int choose_sample_repeat(
    const char* page,
    std::size_t size,
    std::uint64_t seed
) {
    if (size < SAMPLE_CHUNK_SIZE) {
        return 0;
    }

    Rng rng(seed);

    std::uint32_t votes[MAX_STRIDE + 1] = {0};

    struct Gram {
        std::uint32_t key;
        std::uint16_t pos;
    };

    for (int c = 0; c < SAMPLE_CHUNKS; ++c) {
        const std::size_t offset =
            rng.below(size - SAMPLE_CHUNK_SIZE + 1);

        const char* chunk = page + offset;
        const std::size_t grams_count = SAMPLE_CHUNK_SIZE - 3;

        Gram grams[SAMPLE_CHUNK_SIZE - 3];

        for (std::size_t i = 0; i < grams_count; ++i) {
            grams[i] = {
                read4(chunk + i),
                static_cast<std::uint16_t>(i)
            };
        }

        std::sort(
            grams,
            grams + grams_count,
            [](const Gram& a, const Gram& b) {
                return a.key < b.key;
            }
        );

        std::size_t i = 0;

        while (i < grams_count) {
            std::size_t j = i + 1;

            while (j < grams_count &&
                   grams[j].key == grams[i].key) {
                ++j;
            }

            for (std::size_t a = i; a < j; ++a) {
                for (std::size_t b = a + 1; b < j; ++b) {
                    const std::size_t distance =
                        grams[b].pos - grams[a].pos;

                    if (distance >=
                            static_cast<std::size_t>(MIN_STRIDE) &&
                        distance <=
                            static_cast<std::size_t>(MAX_STRIDE)) {

                        ++votes[distance];
                    }
                }
            }

            i = j;
        }
    }

    int best = 0;

    for (int d = MIN_STRIDE; d <= MAX_STRIDE; ++d) {
        if (votes[d] > votes[best]) {
            best = d;
        }
    }

    if (best == 0 ||
        static_cast<int>(votes[best]) < g_sample_min_votes) {
        return 0;
    }

    return best;
}

struct Strategy {
    std::uint64_t compressed = 0;
    std::uint64_t decision_ns = 0;
    std::uint64_t transform_ns = 0;
    std::uint64_t compress_ns = 0;
    // index 0 = без преобразования, index s = stride s
    std::vector<std::uint64_t> chosen;

    Strategy() : chosen(MAX_STRIDE + 1, 0) {}
};

void accumulate(Strategy& total, const Strategy& part) {
    total.compressed += part.compressed;
    total.decision_ns += part.decision_ns;
    total.transform_ns += part.transform_ns;
    total.compress_ns += part.compress_ns;

    for (int i = 0; i <= MAX_STRIDE; ++i) {
        total.chosen[i] += part.chosen[i];
    }
}

struct GlobalTotals {
    std::uint64_t input = 0;
    std::uint64_t pages = 0;
    std::uint64_t baseline = 0;
    std::uint64_t oracle = 0;
    std::uint64_t baseline_ns = 0;
    Strategy lag_byte;
    Strategy lag_gram;
    Strategy shuffle;
    Strategy sample_rep;
};

GlobalTotals g_totals;

std::string top_distribution(
    const std::vector<std::uint64_t>& chosen,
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

    const std::size_t shown = std::min<std::size_t>(items.size(), 6);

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

std::uint64_t elapsed_ns(
    std::chrono::steady_clock::time_point start
) {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start
        ).count()
    );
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
    // Метрика: (uncompressed − compressed) / uncompressed × 100%.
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

bool benchmark_file(
    const fs::path& file,
    std::ofstream& report,
    ShuffleProbe& probe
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

    std::vector<std::uint64_t> fixed(MAX_STRIDE + 1, 0);
    std::vector<std::uint64_t> fixed_transform_ns(MAX_STRIDE + 1, 0);
    std::vector<std::uint64_t> fixed_compress_ns(MAX_STRIDE + 1, 0);

    Strategy lag_byte;
    Strategy lag_gram;
    Strategy shuffle;
    Strategy sample_rep;

    std::vector<int> sizes(MAX_STRIDE + 1, 0);
    std::vector<std::uint64_t> page_transform_ns(MAX_STRIDE + 1, 0);
    std::vector<std::uint64_t> page_compress_ns(MAX_STRIDE + 1, 0);

    int reuse_left = 0;
    int last_shuffle_choice = 0;
    int last_sample_choice = 0;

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

        const std::uint64_t seed =
            pages * 0x9E3779B97F4A7C15ull;

        // Решения принимаются до сжатия, только по статистикам.
        auto decision_start = Clock::now();

        const int chosen_byte = choose_lag_byte(
            page.data(),
            bytes_read,
            seed ^ 0x1111111111111111ull
        );

        lag_byte.decision_ns += elapsed_ns(decision_start);

        decision_start = Clock::now();

        const int chosen_gram = choose_lag_gram(
            page.data(),
            bytes_read,
            seed ^ 0x2222222222222222ull
        );

        lag_gram.decision_ns += elapsed_ns(decision_start);

        int chosen_shuffle = 0;
        int chosen_sample = 0;

        if (reuse_left == 0) {
            decision_start = Clock::now();

            chosen_shuffle = choose_shuffle(
                page.data(),
                bytes_read,
                seed ^ 0x3333333333333333ull,
                probe
            );

            shuffle.decision_ns += elapsed_ns(decision_start);

            decision_start = Clock::now();

            chosen_sample = choose_sample_repeat(
                page.data(),
                bytes_read,
                seed ^ 0x4444444444444444ull
            );

            sample_rep.decision_ns += elapsed_ns(decision_start);

            last_shuffle_choice = chosen_shuffle;
            last_sample_choice = chosen_sample;
            reuse_left = g_reuse_pages;
        } else {
            chosen_shuffle = last_shuffle_choice;
            chosen_sample = last_sample_choice;
            --reuse_left;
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

            fixed_transform_ns[stride] +=
                page_transform_ns[stride];

            const auto compress_start = Clock::now();

            const int compressed_size = LZ4_compress_default(
                transformed.data(),
                compressed.data(),
                static_cast<int>(bytes_read),
                max_compressed_size
            );

            page_compress_ns[stride] =
                elapsed_ns(compress_start);

            fixed_compress_ns[stride] +=
                page_compress_ns[stride];

            if (compressed_size <= 0) {
                std::cerr << "LZ4 compression failed: "
                          << file << ", page " << pages
                          << ", stride " << stride << '\n';
                return false;
            }

            fixed[stride] +=
                static_cast<std::uint64_t>(compressed_size);

            sizes[stride] = compressed_size;

            if (compressed_size < best_size) {
                best_size = compressed_size;
            }
        }

        oracle_bytes += static_cast<std::uint64_t>(best_size);

        const auto add_choice =
            [&](Strategy& strategy, int chosen) {
                strategy.compressed +=
                    static_cast<std::uint64_t>(sizes[chosen]);

                ++strategy.chosen[chosen];

                if (chosen == 0) {
                    strategy.compress_ns += baseline_page_ns;
                } else {
                    strategy.transform_ns +=
                        page_transform_ns[chosen];
                    strategy.compress_ns +=
                        page_compress_ns[chosen];
                }
            };

        add_choice(lag_byte, chosen_byte);
        add_choice(lag_gram, chosen_gram);
        add_choice(shuffle, chosen_shuffle);
        add_choice(sample_rep, chosen_sample);
    }

    if (pages == 0) {
        std::cerr << "Input file is empty: "
                  << file << '\n';
        return false;
    }

    // Лучший фиксированный stride (включая "без преобразования").
    int fixed_stride = 0;
    std::uint64_t fixed_bytes = baseline_bytes;

    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        if (fixed[stride] > 0 &&
            fixed[stride] < fixed_bytes) {

            fixed_bytes = fixed[stride];
            fixed_stride = stride;
        }
    }

    report
        << "\n## File: `"
        << markdown_escape(file.string())
        << "`\n\n";

    report << "- Pages: " << pages << "\n";
    report << "- Input bytes: " << input_bytes << "\n";
    report << "- Page size: 4096 bytes (4 KiB)\n";

    report
        << "- Candidates: no transform (baseline), "
        << "strides 2–32\n";

    report
        << "- Heuristics use only sampled byte statistics "
        << "of the raw page; no trial compression\n";

    report
        << "- Shuffle-density rule: rate ≥ "
        << std::fixed << std::setprecision(3)
        << g_shuffle_min_rate
        << ", ≥ " << g_shuffle_rel_margin << "× raw"
        << ", ≥ raw + " << g_shuffle_abs_margin
        << "; samples per stride: " << g_shuffle_samples
        << "\n";

    report
        << "- Stride reuse: decision every "
        << (g_reuse_pages + 1) << " page(s), applied to "
        << g_reuse_pages << " following page(s)\n";

    report
        << "- Sample-repeat rule: "
        << SAMPLE_CHUNKS << " random chunks × "
        << SAMPLE_CHUNK_SIZE << " bytes each; stride from "
        << "distances of repeated 4-grams in the sample, ≥ "
        << g_sample_min_votes << " vote(s)\n\n";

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

    write_row(report, "lag-byte heuristic",
              input_bytes, baseline_bytes, lag_byte.compressed,
              lag_byte.decision_ns, lag_byte.transform_ns,
              lag_byte.compress_ns);

    write_row(report, "lag-4gram heuristic",
              input_bytes, baseline_bytes, lag_gram.compressed,
              lag_gram.decision_ns, lag_gram.transform_ns,
              lag_gram.compress_ns);

    write_row(report, "shuffle-density heuristic",
              input_bytes, baseline_bytes, shuffle.compressed,
              shuffle.decision_ns, shuffle.transform_ns,
              shuffle.compress_ns);

    write_row(report, "sample-repeat heuristic",
              input_bytes, baseline_bytes, sample_rep.compressed,
              sample_rep.decision_ns, sample_rep.transform_ns,
              sample_rep.compress_ns);

    write_row(
        report,
        fixed_stride == 0
            ? "fixed best stride (none)"
            : "fixed best stride (s" +
                  std::to_string(fixed_stride) + ")",
        input_bytes,
        baseline_bytes,
        fixed_bytes,
        0,
        fixed_stride == 0 ? 0 : fixed_transform_ns[fixed_stride],
        fixed_stride == 0
            ? baseline_ns
            : fixed_compress_ns[fixed_stride]
    );

    write_row(report, "oracle (per-page best)",
              input_bytes, baseline_bytes, oracle_bytes,
              0, 0, 0, false);

    report
        << "\n- Chosen strides (lag-byte): "
        << top_distribution(lag_byte.chosen, pages) << "\n";

    report
        << "- Chosen strides (lag-4gram): "
        << top_distribution(lag_gram.chosen, pages) << "\n";

    report
        << "- Chosen strides (shuffle-density): "
        << top_distribution(shuffle.chosen, pages) << "\n";

    report
        << "- Chosen strides (sample-repeat): "
        << top_distribution(sample_rep.chosen, pages) << "\n";

    const double baseline_gain =
        static_cast<double>(baseline_bytes) -
        static_cast<double>(oracle_bytes);

    if (baseline_gain > 0.0) {
        const auto captured =
            [&](std::uint64_t compressed) {
                return 100.0 *
                       (static_cast<double>(baseline_bytes) -
                        static_cast<double>(compressed)) /
                       baseline_gain;
            };

        report
            << "- Oracle headroom captured: lag-byte "
            << std::fixed << std::setprecision(1)
            << captured(lag_byte.compressed)
            << "%, lag-4gram " << captured(lag_gram.compressed)
            << "%, shuffle-density " << captured(shuffle.compressed)
            << "%, sample-repeat " << captured(sample_rep.compressed)
            << "%\n";
    }

    report
        << "\n\\* (uncomp−comp)/uncomp = (input bytes − compressed bytes) "
        << "/ uncompressed bytes × 100%. Times are summed over pages: "
        << "decision = sampled statistics; transform = stride "
        << "de-interleaving for the chosen stride; compression = LZ4. "
        << "Total and throughput include all three. Fixed best stride "
        << "uses the whole-file optimum chosen with full knowledge; "
        << "oracle requires trial compression of every candidate and "
        << "is not a deployable strategy.\n";

    report.flush();

    g_totals.input += input_bytes;
    g_totals.pages += pages;
    g_totals.baseline += baseline_bytes;
    g_totals.oracle += oracle_bytes;
    g_totals.baseline_ns += baseline_ns;
    accumulate(g_totals.lag_byte, lag_byte);
    accumulate(g_totals.lag_gram, lag_gram);
    accumulate(g_totals.shuffle, shuffle);
    accumulate(g_totals.sample_rep, sample_rep);

    const std::uint64_t adaptive_ns =
        shuffle.decision_ns + shuffle.transform_ns +
        shuffle.compress_ns;

    std::cout
        << "Processed " << file
        << ": " << pages << " page(s); baseline "
        << baseline_bytes << " B; adaptive "
        << shuffle.compressed << " B; oracle "
        << oracle_bytes << " B; total "
        << std::fixed << std::setprecision(2)
        << (static_cast<double>(adaptive_ns) / 1.0e6)
        << " ms (" << throughput_mib_s(input_bytes, adaptive_ns)
        << " MiB/s).\n";

    return true;
}

int main(int argc, char* argv[]) {
    if (const char* v = std::getenv("ADAPT_MIN_RATE")) {
        g_shuffle_min_rate = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_REL")) {
        g_shuffle_rel_margin = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_ABS")) {
        g_shuffle_abs_margin = std::atof(v);
    }

    if (const char* v = std::getenv("ADAPT_SAMPLES")) {
        g_shuffle_samples = std::max(1, std::atoi(v));
    }

    if (const char* v = std::getenv("ADAPT_REUSE")) {
        g_reuse_pages = std::max(0, std::atoi(v));
    }

    if (const char* v = std::getenv("ADAPT_SAMPLE_MIN_VOTES")) {
        g_sample_min_votes = std::max(1, std::atoi(v));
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
            << "# Adaptive stride benchmark (page-level)\n\n"
            << "Each 4 KiB page is compressed with no transform "
            << "(baseline) and with strides 2 through 32. "
            << "Heuristics choose a per-page stride using only "
            << "sampled byte statistics of the raw page — "
            << "no trial compression is used in the decision. "
            << "Oracle is the per-page minimum over all candidates, "
            << "i.e. the upper bound if the best stride were known "
            << "in advance. Gain is reported as "
            << "(uncompressed − compressed) / uncompressed × 100%. "
            << "Time is split into decision (sampled statistics), "
            << "stride transform, and LZ4 compression; "
            << "end-to-end throughput includes all three.\n";
    }

    report << "\n---\n\n";

    report
        << "# Benchmark run: "
        << std::chrono::system_clock::to_time_t(
            std::chrono::system_clock::now()
        )
        << "\n";

    ShuffleProbe probe;

    bool all_ok = true;

    for (int i = 2; i < argc; ++i) {
        if (!benchmark_file(argv[i], report, probe)) {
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
                  g_totals.baseline, 0, 0, g_totals.baseline_ns);

        write_row(report, "lag-byte heuristic",
                  g_totals.input, g_totals.baseline,
                  g_totals.lag_byte.compressed,
                  g_totals.lag_byte.decision_ns,
                  g_totals.lag_byte.transform_ns,
                  g_totals.lag_byte.compress_ns);

        write_row(report, "lag-4gram heuristic",
                  g_totals.input, g_totals.baseline,
                  g_totals.lag_gram.compressed,
                  g_totals.lag_gram.decision_ns,
                  g_totals.lag_gram.transform_ns,
                  g_totals.lag_gram.compress_ns);

        write_row(report, "shuffle-density heuristic",
                  g_totals.input, g_totals.baseline,
                  g_totals.shuffle.compressed,
                  g_totals.shuffle.decision_ns,
                  g_totals.shuffle.transform_ns,
                  g_totals.shuffle.compress_ns);

        write_row(report, "sample-repeat heuristic",
                  g_totals.input, g_totals.baseline,
                  g_totals.sample_rep.compressed,
                  g_totals.sample_rep.decision_ns,
                  g_totals.sample_rep.transform_ns,
                  g_totals.sample_rep.compress_ns);

        write_row(report, "oracle (per-page best)",
                  g_totals.input, g_totals.baseline,
                  g_totals.oracle, 0, 0, 0, false);

        report.flush();

        const std::uint64_t adaptive_ns =
            g_totals.shuffle.decision_ns +
            g_totals.shuffle.transform_ns +
            g_totals.shuffle.compress_ns;

        std::cout
            << "\nOverall: " << g_totals.pages << " pages, "
            << g_totals.input << " bytes\n"
            << "  baseline " << g_totals.baseline
            << " B (" << std::fixed << std::setprecision(2)
            << throughput_mib_s(g_totals.input, g_totals.baseline_ns)
            << " MiB/s)\n"
            << "  adaptive " << g_totals.shuffle.compressed
            << " B, total "
            << (static_cast<double>(adaptive_ns) / 1.0e6)
            << " ms ("
            << throughput_mib_s(g_totals.input, adaptive_ns)
            << " MiB/s)\n"
            << "  oracle " << g_totals.oracle
            << " B\n";
    }

    return all_ok ? 0 : 2;
}