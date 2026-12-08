#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <ranges>
#include <string>
#include <thread>
#include <utility>
#include <vector>

struct ThreadGuard {
    std::thread t;
    ThreadGuard(std::thread t) { this->t = std::move(t); }
    ~ThreadGuard() {
        if (this->t.joinable())
            this->t.join();
    }
    ThreadGuard(ThreadGuard &&) = default;
};

struct Logger {
    std::ofstream file;
    std::mutex mtx;

    Logger(std::ofstream file) { this->file = std::move(file); }

    void log(const std::string &msg) {
        std::lock_guard<std::mutex> lock(this->mtx);
        file << msg;
    }
};

struct ScopeTimer {
    std::chrono::steady_clock::time_point t;
    std::string label;
    Logger &logger;
    ScopeTimer(const std::string &s, Logger &l)
        : t(std::chrono::steady_clock::now()), label(s), logger(l) {}
    ~ScopeTimer() {
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - this->t)
                            .count();
        this->logger.log(this->label + ":" + std::to_string(duration) + "\n");
    }
};

bool is_prime(std::size_t n) {
    if (n < 2)
        return false;
    if (n % 2 == 0)
        return n == 2;
    for (std::size_t i = 3; i <= n / i; i += 2) {
        if (n % i == 0)
            return false;
    }
    return true;
}

void primecruncher(std::size_t end, const std::string &worker_name,
                   Logger &log_file_logger, Logger &output_file_logger,
                   std::atomic<size_t> &ac) {
    ScopeTimer scope_timer(worker_name, log_file_logger);

    std::string result;

    while (true) {
        std::size_t chunk_start = ac.fetch_add(10'000);
        if (chunk_start >= end)
            break;

        std::size_t chunk_end = std::min(chunk_start + 10'000, end);
        for (auto s : std::views::iota(chunk_start, chunk_end)) {
            if (is_prime(s)) {
                result += std::to_string(s) + ", ";
            }
        }
        result += "\n";
    }
    output_file_logger.log(result);
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        std::cerr << "do this: primecruncher [start] [end]" << std::endl;
        return 1;
    }
    std::size_t start, end;
    auto [p1, ec1] = std::from_chars(
        argv[1], argv[1] + std::char_traits<char>::length(argv[1]), start);
    auto [p2, ec2] = std::from_chars(
        argv[2], argv[2] + std::char_traits<char>::length(argv[2]), end);

    if (ec1 != std::errc{} || *p1 != '\0' || ec2 != std::errc{} ||
        *p2 != '\0') {
        std::cerr << "start and end must be valid integers\n";
        return 1;
    }
    if (end < start)
        std::swap(start, end);

    unsigned int max_threads = std::thread::hardware_concurrency();
    if (max_threads == 0)
        max_threads = 4;

    std::atomic<std::size_t> ac{start};
    Logger l(std::ofstream("file.txt"));
    Logger o(std::ofstream("primes"));
    auto threads = std::vector<ThreadGuard>();

    for (auto i : std::views::iota(0u, max_threads)) {
        threads.push_back(ThreadGuard(std::thread(
            primecruncher, end, "prime worker: " + std::to_string(i),
            std::ref(l), std::ref(o), std::ref(ac))));
    }
    return 0;
}
