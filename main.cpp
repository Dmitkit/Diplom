
#include <lz4.h>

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
constexpr int MIN_STRIDE = 2;
constexpr int MAX_STRIDE = 32;

// Индекс метрик бейслайна (сжатие без преобразования).
constexpr int BASELINE = 1;

using Clock = std::chrono::steady_clock;

struct Metrics {
    std::uint64_t pages = 0;
    std::uint64_t input_bytes = 0;
    std::uint64_t compressed_bytes = 0;
    std::uint64_t compression_ns = 0;
    std::uint64_t best_pages = 0;
};

// Обратимое преобразование страницы.
// Сначала идут байты с индексами 0, stride, 2*stride...
// Затем 1, 1+stride, 1+2*stride и т.д.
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

// Экранирование Markdown-таблиц.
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

    std::vector<Metrics> metrics(MAX_STRIDE + 1);

    std::uint64_t page_count = 0;

    // Читаем файл блоками по 4096 байт.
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

        ++page_count;

        // Бейслайн: сжимаем страницу без преобразования.
        const auto baseline_start = Clock::now();

        const int baseline_size =
            LZ4_compress_default(
                page.data(),
                compressed.data(),
                static_cast<int>(bytes_read),
                max_compressed_size
            );

        const auto baseline_stop = Clock::now();

        if (baseline_size <= 0) {
            std::cerr
                << "LZ4 baseline compression failed: "
                << file
                << ", page " << page_count
                << '\n';

            return false;
        }

        Metrics& baseline = metrics[BASELINE];

        ++baseline.pages;

        baseline.input_bytes += bytes_read;

        baseline.compressed_bytes +=
            static_cast<std::uint64_t>(
                baseline_size
            );

        baseline.compression_ns +=
            static_cast<std::uint64_t>(
                std::chrono::duration_cast<
                    std::chrono::nanoseconds
                >(baseline_stop - baseline_start).count()
            );

        int best_stride = BASELINE;
        int best_compressed_size = baseline_size;

        // Проверяем все stride от 2 до 32.
        for (int stride = MIN_STRIDE;
             stride <= MAX_STRIDE;
             ++stride) {

            std::vector<char> transformed =
                apply_stride(
                    page.data(),
                    bytes_read,
                    stride
                );

            // Измеряем только время сжатия LZ4.
            const auto start = Clock::now();

            const int compressed_size =
                LZ4_compress_default(
                    transformed.data(),
                    compressed.data(),
                    static_cast<int>(bytes_read),
                    max_compressed_size
                );

            const auto stop = Clock::now();

            if (compressed_size <= 0) {
                std::cerr
                    << "LZ4 compression failed: "
                    << file
                    << ", page " << page_count
                    << ", stride " << stride
                    << '\n';

                return false;
            }

            Metrics& m = metrics[stride];

            ++m.pages;

            m.input_bytes += bytes_read;

            m.compressed_bytes +=
                static_cast<std::uint64_t>(
                    compressed_size
                );

            m.compression_ns +=
                static_cast<std::uint64_t>(
                    std::chrono::duration_cast<
                        std::chrono::nanoseconds
                    >(stop - start).count()
                );

            // Ищем stride с минимальным размером результата.
            if (compressed_size < best_compressed_size) {
                best_compressed_size = compressed_size;
                best_stride = stride;
            }
        }

        // Учитываем победу лучшего stride для страницы.
        ++metrics[best_stride].best_pages;
    }

    if (page_count == 0) {
        std::cerr << "Input file is empty: "
                  << file << '\n';

        return false;
    }

    // Записываем результаты в Markdown.
    report
        << "\n## File: `"
        << markdown_escape(file.string())
        << "`\n\n";

    report << "- Page size: 4096 bytes (4 KiB)\n";
    report << "- Pages processed: " << page_count << "\n";
    report << "- Strides tested: 2–32 "
           << "(plus baseline without transform)\n";

    report
        << "- Transform: stable de-interleaving "
        << "by index modulo stride\n";

    report
        << "- Compression: LZ4 default block compressor\n\n";

    report
        << "| Stride | Pages | Best pages | "
        << "Compressed bytes | Compression ratio | "
        << "Avg. compressed/page | Compression time (ms) | "
        << "Throughput (MiB/s) |\n";

    report
        << "|---:|---:|---:|---:|---:|---:|---:|---:|\n";

    const auto write_row =
        [&](const std::string& label, const Metrics& m) {
            const double ratio =
                m.compressed_bytes == 0
                    ? 0.0
                    : static_cast<double>(m.input_bytes) /
                      static_cast<double>(m.compressed_bytes);

            const double avg_page =
                m.pages == 0
                    ? 0.0
                    : static_cast<double>(m.compressed_bytes) /
                      static_cast<double>(m.pages);

            const double time_ms =
                static_cast<double>(m.compression_ns) / 1.0e6;

            const double seconds =
                static_cast<double>(m.compression_ns) / 1.0e9;

            const double throughput =
                seconds == 0.0
                    ? 0.0
                    : (static_cast<double>(m.input_bytes) /
                       (1024.0 * 1024.0)) / seconds;

            report
                << "| " << label
                << " | " << m.pages
                << " | " << m.best_pages
                << " | " << m.compressed_bytes
                << " | " << std::fixed
                << std::setprecision(4) << ratio
                << " | " << std::setprecision(2) << avg_page
                << " | " << std::setprecision(3) << time_ms
                << " | " << std::setprecision(2) << throughput
                << " |\n";
        };

    // Бейслайн: сжатие без stride-преобразования.
    write_row("none", metrics[BASELINE]);

    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        write_row(std::to_string(stride), metrics[stride]);
    }

    report
        << "\n\\* Compression ratio = original bytes / "
        << "compressed bytes. Higher is better. "
        << "Throughput measures compression only; "
        << "stride-transform time is not included. "
        << "Row \"none\" is the baseline: LZ4 without "
        << "any stride transform.\n";

    report.flush();

    std::cout
        << "Processed " << file
        << ": " << page_count
        << " page(s). Results appended to report.\n";

    return true;
}

int main(int argc, char* argv[]) {

    if (argc < 3) {
        std::cerr
            << "Usage: " << argv[0]
            << " results.md input_file [input_file ...]\n";

        return 1;
    }

    const fs::path report_path(argv[1]);

    const bool report_exists =
        fs::exists(report_path);

    const bool report_nonempty =
        report_exists &&
        fs::file_size(report_path) > 0;

    // Открываем файл в режиме добавления.
    std::ofstream report(
        report_path,
        std::ios::app
    );

    if (!report) {
        std::cerr
            << "Cannot open report file: "
            << report_path << '\n';

        return 1;
    }

    // Создаём заголовок, если файл пустой или отсутствует.
    if (!report_nonempty) {
        report
            << "# LZ4 stride benchmark results\n\n"
            << "Each input file is processed in "
            << "independent 4 KiB pages. "
            << "For each page, a baseline without transform "
            << "and strides 2 through 32 are tested.\n";
    }

    report << "\n---\n\n";

    report
        << "# Benchmark run: "
        << std::chrono::system_clock::to_time_t(
            std::chrono::system_clock::now()
        )
        << "\n";

    bool all_ok = true;

    // Обрабатываем все переданные файлы.
    for (int i = 2; i < argc; ++i) {
        if (!benchmark_file(argv[i], report)) {
            all_ok = false;
        }
    }

    return all_ok ? 0 : 2;
}
