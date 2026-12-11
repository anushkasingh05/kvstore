#pragma once

#include "kvstore/CommandHandler.hpp"
#include "kvstore/KVStore.hpp"
#include "kvstore/Socket.hpp"
#include "kvstore/ThreadPool.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

namespace kvstore {

/**
 * Multithreaded TCP server that accepts incoming connections and dispatches
 * each client session to a fixed-size ThreadPool.
 */
class Server {
public:
    Server(std::uint16_t port = 8080, std::size_t num_threads = 4);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;
    Server(Server&&) = delete;
    Server& operator=(Server&&) = delete;

    // Bind, listen, and run the accept loop until stop() is called (e.g., via SIGINT).
    void run();

    // Signal the server to stop accepting new connections and exit cleanly.
    void stop();

    // Expose the bound port (useful if port 0 is passed to bind an ephemeral port).
    std::uint16_t port() const noexcept { return port_; }

private:
    void handle_client(Socket client_socket, const std::string& client_ip);
    void log(const std::string& message);

    std::uint16_t port_;
    KVStore store_;
    ThreadPool pool_;
    Socket listen_socket_;
    std::atomic<bool> running_{false};
    std::mutex log_mutex_;
};

} // namespace kvstore
