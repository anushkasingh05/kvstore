#include "kvstore/Socket.hpp"

#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace kvstore {

Socket::Socket(int fd) noexcept : fd_(fd) {}

Socket::~Socket() {
    close();
}

Socket::Socket(Socket&& other) noexcept
    : fd_(other.fd_), read_buffer_(std::move(other.read_buffer_)) {
    // Leave moved-from object in a safe empty state so its destructor won't close our fd.
    other.fd_ = -1;
}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        // Release any file descriptor currently owned by this object first.
        close();
        fd_ = other.fd_;
        read_buffer_ = std::move(other.read_buffer_);
        other.fd_ = -1;
    }
    return *this;
}

void Socket::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    read_buffer_.clear();
}

int Socket::wait_readable(int timeout_ms) const {
    if (!is_valid()) {
        return -1;
    }
    if (!read_buffer_.empty()) {
        return 1;
    }

    struct pollfd pfd {};
    pfd.fd = fd_;
    pfd.events = POLLIN;

    const int ret = ::poll(&pfd, 1, timeout_ms);
    if (ret < 0 && errno == EINTR) {
        return 0;
    }
    return ret;
}

bool Socket::read_line(std::string& line) {
    if (!is_valid()) {
        return false;
    }

    while (true) {
        // Check if a complete '\n'-terminated line is already buffered.
        const std::size_t newline_pos = read_buffer_.find('\n');
        if (newline_pos != std::string::npos) {
            line = read_buffer_.substr(0, newline_pos);
            // Strip optional '\r' for CRLF line endings (e.g., telnet).
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            read_buffer_.erase(0, newline_pos + 1);
            return true;
        }

        char buffer[4096];
        const ssize_t bytes_read = ::recv(fd_, buffer, sizeof(buffer), 0);
        if (bytes_read > 0) {
            read_buffer_.append(buffer, static_cast<std::size_t>(bytes_read));
            continue;
        }

        if (bytes_read == 0) {
            // Peer closed the connection. Flush any remaining partial line once.
            if (!read_buffer_.empty()) {
                line = std::move(read_buffer_);
                read_buffer_.clear();
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                return true;
            }
            return false;
        }

        // Retry if interrupted by a signal; otherwise treat as connection error.
        if (errno == EINTR) {
            continue;
        }
        return false;
    }
}

bool Socket::send_all(const std::string& data) {
    if (!is_valid()) {
        return false;
    }

    std::size_t total_sent = 0;
    while (total_sent < data.size()) {
        // MSG_NOSIGNAL avoids terminating the process with SIGPIPE if peer closed early.
        const ssize_t sent = ::send(
            fd_,
            data.data() + total_sent,
            data.size() - total_sent,
            MSG_NOSIGNAL);

        if (sent < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (sent == 0) {
            return false;
        }
        total_sent += static_cast<std::size_t>(sent);
    }

    return true;
}

} // namespace kvstore
