#include <lz4.h>
#include <lz4hc.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

constexpr std::size_t PAGE_SIZE = 4096;

using Clock = std::chrono::steady_clock;

struct Level {
    const char* family;
    int value;
};

struct Result {
    const char* family;
    int value;
    std::uint64_t compressed = 0;
    std::uint64_t ns = 0;
};

std::uint64_t elapsed_ns(Clock::time_point start) {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            Clock::now() - start
        ).count()
    );
}

int main(int argc, char* argv[]) {
    const fs::path file =
        argc > 1 ? fs::path(argv[1]) : fs::path("data/datastore");
    const fs::path csv =
        argc > 2 ? fs::path(argv[2])
                 : fs::path("artifacts/lz4_pareto_datastore.csv");

    const std::uint64_t input_bytes = fs::file_size(file);

    const std::vector<Level> levels = {
        {"fast", 1}, {"fast", 2}, {"fast", 3}, {"fast", 4},
        {"fast", 6}, {"fast", 8}, {"fast", 12}, {"fast", 16},
        {"fast", 24}, {"fast", 32}, {"fast", 48}, {"fast", 64},
        {"hc", 2}, {"hc", 3}, {"hc", 4}, {"hc", 5},
        {"hc", 6}, {"hc", 7}, {"hc", 8}, {"hc", 9},
        {"hc", 10}, {"hc", 11}, {"hc", 12}
    };

    const int max_compressed =
        LZ4_compressBound(static_cast<int>(PAGE_SIZE));

    std::vector<char> page(PAGE_SIZE);
    std::vector<char> compressed(
        static_cast<std::size_t>(max_compressed)
    );
    std::vector<char> hc_state(
        static_cast<std::size_t>(LZ4_sizeofStateHC())
    );

    std::vector<Result> results;

    const std::string filter = argc > 3 ? argv[3] : "";
    const int repetitions = (filter == "fast") ? 2 : 1;

    for (const Level& level : levels) {
        if (!filter.empty() && filter != level.family) {
            continue;
        }

        Result best;
        bool have_best = false;

        for (int rep = 0; rep < repetitions; ++rep) {
            std::ifstream input(file, std::ios::binary);

            if (!input) {
                std::cerr << "Cannot open " << file << '\n';
                return 1;
            }

            Result r;
            r.family = level.family;
            r.value = level.value;

            while (input) {
                input.read(
                    page.data(),
                    static_cast<std::streamsize>(PAGE_SIZE)
                );

                const std::size_t n =
                    static_cast<std::size_t>(input.gcount());

                if (n == 0) {
                    break;
                }

                const auto start = Clock::now();

                int size = 0;

                if (std::string(level.family) == "fast") {
                    size = LZ4_compress_fast(
                        page.data(),
                        compressed.data(),
                        static_cast<int>(n),
                        max_compressed,
                        level.value
                    );
                } else {
                    size = LZ4_compress_HC_extStateHC(
                        hc_state.data(),
                        page.data(),
                        compressed.data(),
                        static_cast<int>(n),
                        max_compressed,
                        level.value
                    );
                }

                r.ns += elapsed_ns(start);

                if (size <= 0) {
                    std::cerr << "Compression failed: "
                              << level.family << " " << level.value
                              << '\n';
                    return 1;
                }

                r.compressed += static_cast<std::uint64_t>(size);
            }

            if (!have_best || r.ns < best.ns) {
                best = r;
                have_best = true;
            }
        }

        results.push_back(best);

        const double speed =
            (static_cast<double>(input_bytes) / (1024.0 * 1024.0)) /
            (static_cast<double>(best.ns) / 1.0e9);

        const double efficiency =
            100.0 *
            (static_cast<double>(input_bytes) -
             static_cast<double>(best.compressed)) /
            static_cast<double>(input_bytes);

        std::cout
            << level.family << " " << std::setw(2) << level.value
            << ": " << best.compressed << " B, "
            << std::fixed << std::setprecision(2)
            << efficiency << "%, "
            << (static_cast<double>(best.ns) / 1.0e6) << " ms, "
            << speed << " MiB/s" << std::endl;
    }

    std::ofstream out(csv);

    out << "family,level,compressed_bytes,efficiency_pct,time_ms,speed_mib_s\n";

    for (const Result& r : results) {
        const double speed =
            (static_cast<double>(input_bytes) / (1024.0 * 1024.0)) /
            (static_cast<double>(r.ns) / 1.0e9);

        const double efficiency =
            100.0 *
            (static_cast<double>(input_bytes) -
             static_cast<double>(r.compressed)) /
            static_cast<double>(input_bytes);

        out << r.family << "," << r.value << ","
            << r.compressed << ","
            << std::fixed << std::setprecision(4) << efficiency << ","
            << std::setprecision(3)
            << (static_cast<double>(r.ns) / 1.0e6) << ","
            << std::setprecision(3) << speed << "\n";
    }

    return 0;
}