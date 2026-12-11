#include "kvstore/Server.hpp"

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::atomic<kvstore::Server*> g_server{nullptr};

void handle_sigint(int /*signum*/) {
    if (kvstore::Server* server = g_server.load()) {
        server->stop();
    }
}

bool parse_positive_int(const char* str, long& out) {
    if (str == nullptr || *str == '\0') {
        return false;
    }
    char* end = nullptr;
    const long val = std::strtol(str, &end, 10);
    if (end == str || *end != '\0' || val <= 0) {
        return false;
    }
    out = val;
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    std::uint16_t port = 8080;
    std::size_t num_threads = 4;

    if (argc > 3) {
        std::cerr << "Usage: " << argv[0] << " [port] [num_threads]\n";
        return 1;
    }

    if (argc >= 2) {
        long parsed_port = 0;
        if (!parse_positive_int(argv[1], parsed_port) || parsed_port > 65535) {
            std::cerr << "Invalid port: " << argv[1] << " (expected 1-65535)\n";
            return 1;
        }
        port = static_cast<std::uint16_t>(parsed_port);
    }

    if (argc == 3) {
        long parsed_threads = 0;
        if (!parse_positive_int(argv[2], parsed_threads)) {
            std::cerr << "Invalid num_threads: " << argv[2] << " (expected >= 1)\n";
            return 1;
        }
        num_threads = static_cast<std::size_t>(parsed_threads);
    }

    // Ignore SIGPIPE so client disconnects mid-send do not terminate the server.
    std::signal(SIGPIPE, SIG_IGN);

    try {
        auto server = std::make_unique<kvstore::Server>(port, num_threads);
        g_server.store(server.get());

        struct sigaction sa {};
        sa.sa_handler = handle_sigint;
        sigemptyset(&sa.sa_mask);
        // Leave SA_RESTART unset so blocking syscalls return EINTR on SIGINT.
        sa.sa_flags = 0;
        sigaction(SIGINT, &sa, nullptr);
        sigaction(SIGTERM, &sa, nullptr);

        server->run();
        g_server.store(nullptr);
    } catch (const std::exception& ex) {
        g_server.store(nullptr);
        std::cerr << "Fatal error: " << ex.what() << '\n';
        return 1;
    }

    return 0;
}
