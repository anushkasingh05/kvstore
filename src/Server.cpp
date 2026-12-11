#include "kvstore/Server.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <memory>
#include <netinet/in.h>
#include <stdexcept>
#include <sys/socket.h>
#include <utility>

namespace kvstore {

Server::Server(std::uint16_t port, std::size_t num_threads)
    : port_(port), pool_(num_threads) {}

Server::~Server() {
    stop();
}

void Server::stop() {
    running_.store(false);
}

void Server::log(const std::string& message) {
    std::lock_guard<std::mutex> lock(log_mutex_);
    std::cout << message << std::endl;
}

void Server::run() {
    const int raw_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (raw_fd < 0) {
        throw std::runtime_error(std::string("socket() failed: ") + std::strerror(errno));
    }

    // Wrap immediately in Socket for RAII cleanup if any setup step fails.
    Socket listen_sock(raw_fd);

    const int opt = 1;
    if (::setsockopt(listen_sock.fd(), SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        throw std::runtime_error(std::string("setsockopt(SO_REUSEADDR) failed: ") + std::strerror(errno));
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (::bind(listen_sock.fd(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) < 0) {
        throw std::runtime_error(std::string("bind() failed: ") + std::strerror(errno));
    }

    // Resolve the actual assigned port if 0 (ephemeral) was requested.
    if (port_ == 0) {
        sockaddr_in bound_addr{};
        socklen_t len = sizeof(bound_addr);
        if (::getsockname(listen_sock.fd(), reinterpret_cast<sockaddr*>(&bound_addr), &len) == 0) {
            port_ = ntohs(bound_addr.sin_port);
        }
    }

    if (::listen(listen_sock.fd(), SOMAXCONN) < 0) {
        throw std::runtime_error(std::string("listen() failed: ") + std::strerror(errno));
    }

    listen_socket_ = std::move(listen_sock);
    running_.store(true);
    log("kvstore_server listening on port " + std::to_string(port_));

    while (running_.load()) {
        // Poll briefly so Ctrl+C (running_ == false) is observed promptly without hanging in accept().
        const int ready = listen_socket_.wait_readable(200);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            break;
        }

        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        const int client_fd = ::accept(
            listen_socket_.fd(),
            reinterpret_cast<sockaddr*>(&client_addr),
            &client_len);

        if (client_fd < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            break;
        }

        Socket client_socket(client_fd);

        char ip_str[INET_ADDRSTRLEN] = "unknown";
        ::inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));
        const std::string client_ip(ip_str);

        log("Client connected: " + client_ip);

        // std::function requires copyable callables in C++17, while Socket is move-only.
        // Wrap the moved Socket in a shared_ptr so ownership moves cleanly into the task.
        auto shared_socket = std::make_shared<Socket>(std::move(client_socket));
        pool_.enqueue([this, shared_socket, client_ip]() {
            handle_client(std::move(*shared_socket), client_ip);
        });
    }

    listen_socket_.close();
    log("Server stopped.");
}

void Server::handle_client(Socket client_socket, const std::string& client_ip) {
    CommandHandler handler(store_);

    while (running_.load()) {
        const int ready = client_socket.wait_readable(200);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            break;
        }

        std::string line;
        if (!client_socket.read_line(line)) {
            break;
        }

        bool should_quit = false;
        const std::string response = handler.handle(line, should_quit);
        if (should_quit) {
            break;
        }

        if (!response.empty() && !client_socket.send_all(response)) {
            break;
        }
    }

    client_socket.close();
    log("Client disconnected: " + client_ip);
}

} // namespace kvstore
