#include <lz4.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

constexpr int MIN_STRIDE = 2;
constexpr int MAX_STRIDE = 32;

// Индекс метрик бейслайна (сжатие без преобразования).
constexpr int BASELINE = 1;

using Clock = std::chrono::steady_clock;

struct Metrics {
    std::uint64_t input_bytes = 0;
    std::uint64_t compressed_bytes = 0;
    std::uint64_t compression_ns = 0;
};

// Обратимое преобразование всего файла.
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
    std::error_code ec;
    const std::uint64_t file_size = fs::file_size(file, ec);

    if (ec) {
        std::cerr << "Cannot get file size: "
                  << file << '\n';
        return false;
    }

    if (file_size == 0) {
        std::cerr << "Input file is empty: "
                  << file << '\n';
        return false;
    }

    // Блочный API LZ4 работает с размерами в пределах int.
    if (file_size > LZ4_MAX_INPUT_SIZE) {
        std::cerr << "File is too large for LZ4 block API: "
                  << file << '\n';
        return false;
    }

    std::ifstream input(file, std::ios::binary);

    if (!input) {
        std::cerr << "Cannot open input file: "
                  << file << '\n';
        return false;
    }

    // Читаем файл целиком в память.
    std::vector<char> data(
        static_cast<std::size_t>(file_size)
    );

    input.read(
        data.data(),
        static_cast<std::streamsize>(file_size)
    );

    if (static_cast<std::uint64_t>(input.gcount()) != file_size) {
        std::cerr << "Cannot read input file: "
                  << file << '\n';
        return false;
    }

    const int src_size = static_cast<int>(file_size);

    const int max_compressed_size =
        LZ4_compressBound(src_size);

    std::vector<char> compressed(
        static_cast<std::size_t>(max_compressed_size)
    );

    std::vector<Metrics> metrics(MAX_STRIDE + 1);

    // Бейслайн: сжимаем файл без преобразования.
    const auto baseline_start = Clock::now();

    const int baseline_size =
        LZ4_compress_default(
            data.data(),
            compressed.data(),
            src_size,
            max_compressed_size
        );

    const auto baseline_stop = Clock::now();

    if (baseline_size <= 0) {
        std::cerr
            << "LZ4 baseline compression failed: "
            << file
            << '\n';

        return false;
    }

    Metrics& baseline = metrics[BASELINE];

    baseline.input_bytes = file_size;

    baseline.compressed_bytes =
        static_cast<std::uint64_t>(
            baseline_size
        );

    baseline.compression_ns =
        static_cast<std::uint64_t>(
            std::chrono::duration_cast<
                std::chrono::nanoseconds
            >(baseline_stop - baseline_start).count()
        );

    int best_stride = BASELINE;
    int best_compressed_size = baseline_size;

    // Проверяем все stride от 2 до 32 на целом файле.
    for (int stride = MIN_STRIDE;
         stride <= MAX_STRIDE;
         ++stride) {

        std::vector<char> transformed =
            apply_stride(
                data.data(),
                data.size(),
                stride
            );

        // Измеряем только время сжатия LZ4.
        const auto start = Clock::now();

        const int compressed_size =
            LZ4_compress_default(
                transformed.data(),
                compressed.data(),
                src_size,
                max_compressed_size
            );

        const auto stop = Clock::now();

        if (compressed_size <= 0) {
            std::cerr
                << "LZ4 compression failed: "
                << file
                << ", stride " << stride
                << '\n';

            return false;
        }

        Metrics& m = metrics[stride];

        m.input_bytes = file_size;

        m.compressed_bytes =
            static_cast<std::uint64_t>(
                compressed_size
            );

        m.compression_ns =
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

    // Записываем результаты в Markdown.
    report
        << "\n## File: `"
        << markdown_escape(file.string())
        << "`\n\n";

    report << "- File size: " << file_size << " bytes\n";
    report << "- Strides tested: 2–32 "
           << "(plus baseline without transform)\n";

    report
        << "- Transform: stable de-interleaving "
        << "by index modulo stride (whole file)\n";

    report
        << "- Compression: LZ4 default block compressor "
        << "(single block, no paging)\n\n";

    report
        << "| Stride | Compressed bytes | "
        << "Compression ratio | Compression time (ms) | "
        << "Throughput (MiB/s) |\n";

    report
        << "|---:|---:|---:|---:|---:|\n";

    const auto write_row =
        [&](const std::string& label, const Metrics& m) {
            const double ratio =
                m.compressed_bytes == 0
                    ? 0.0
                    : static_cast<double>(m.input_bytes) /
                      static_cast<double>(m.compressed_bytes);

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
                << " | " << m.compressed_bytes
                << " | " << std::fixed
                << std::setprecision(4) << ratio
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

    report << "\nBest stride for this file: **";

    if (best_stride == BASELINE) {
        report << "none (no transform)";
    } else {
        report << best_stride;
    }

    report << "**.\n";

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
        << ": " << file_size
        << " bytes. Results appended to report.\n";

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
            << "# LZ4 stride benchmark results (whole file)\n\n"
            << "Each input file is processed as a single whole, "
            << "without splitting into pages. "
            << "For each file, a baseline without transform "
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
