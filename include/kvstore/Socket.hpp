#pragma once

#include <string>

namespace kvstore {

/**
 * RAII wrapper around a POSIX socket file descriptor.
 * Sole ownership: non-copyable, but movable via move constructor and
 * move assignment so sockets can be safely transferred into worker tasks.
 */
class Socket {
public:
    Socket() noexcept = default;
    explicit Socket(int fd) noexcept;
    ~Socket();

    // Copying is deleted so two Socket objects never close the same fd twice.
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Move semantics transfer fd ownership and invalidate the source (-1).
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    int fd() const noexcept { return fd_; }
    bool is_valid() const noexcept { return fd_ >= 0; }
    explicit operator bool() const noexcept { return is_valid(); }

    // Close the underlying file descriptor if currently open.
    void close() noexcept;

    // Wait up to timeout_ms for incoming data (or buffered data).
    // Returns >0 if readable, 0 on timeout, or -1 on error.
    int wait_readable(int timeout_ms) const;

    // Read a single '\n'-terminated line (stripping '\n' and optional '\r').
    // Returns false when the peer disconnects cleanly or a read error occurs.
    bool read_line(std::string& line);

    // Send the entire string, handling partial writes from ::send().
    bool send_all(const std::string& data);

private:
    int fd_ = -1;
    // Buffers excess bytes read across recv() calls when multiple lines arrive together.
    std::string read_buffer_;
};

} // namespace kvstore
