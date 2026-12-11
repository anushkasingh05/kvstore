# kvstore

A multithreaded in-memory TCP key-value server (a mini-Redis) written in modern C++17 using POSIX sockets and the C++ standard library. Multiple clients can connect concurrently using `nc` or `telnet` to store, read, and delete key-value pairs over a simple line-based text protocol.

## Features

- **Concurrent TCP server**: Handles multiple simultaneous client connections via a fixed-size worker thread pool.
- **Thread-safe in-memory storage**: Backed by `std::unordered_map` protected by `std::mutex` and `std::lock_guard`.
- **Plain-text protocol** (case-insensitive commands, supports both `\n` and `\r\n` line endings):
  - `SET <key> <value>` → `OK` (`<value>` may contain spaces)
  - `GET <key>` → `<value>` or `NOT_FOUND`
  - `DEL <key>` → `DELETED` or `NOT_FOUND`
  - `PING` → `PONG`
  - `QUIT` → closes the client connection
  - Invalid / malformed input → `ERR <reason>`
- **RAII resource management**: Safe file descriptor ownership via `Socket`, clean worker shutdown via `ThreadPool`, and smart pointers (`std::unique_ptr`).
- **Graceful shutdown**: Handles `SIGINT` (`Ctrl+C`) cleanly via an atomic running flag.
- **Unit tested**: GoogleTest suite integrated via CMake `FetchContent` and CTest, plus GitHub Actions CI.

## Architecture

### Components

1. **`KVStore`** (`include/kvstore/KVStore.hpp`, `src/KVStore.cpp`)
   Wraps `std::unordered_map<std::string, std::string>` and synchronizes `set`, `get`, `del`, and `size` with a `std::mutex` and `std::lock_guard`.
2. **`ThreadPool`** (`include/kvstore/ThreadPool.hpp`, `src/ThreadPool.cpp`)
   Manages a fixed number of worker threads pulling `std::function<void()>` tasks from a queue protected by a `std::mutex` and `std::condition_variable`. Its destructor sets a stop flag, wakes all threads, drains queued work, and joins every thread.
3. **`Socket`** (`include/kvstore/Socket.hpp`, `src/Socket.cpp`)
   RAII wrapper around a POSIX socket file descriptor. Non-copyable and movable, providing buffered `read_line()` (handling `\n` and `\r\n`) and `send_all()` (handling partial writes).
4. **`CommandHandler`** (`include/kvstore/CommandHandler.hpp`, `src/CommandHandler.cpp`)
   Implements the **Command design pattern** with an abstract `Command` base class and concrete `SetCommand`, `GetCommand`, `DelCommand`, `PingCommand`, and `QuitCommand` classes. Pure logic with zero socket dependencies.
5. **`Server`** (`include/kvstore/Server.hpp`, `src/Server.cpp`)
   Sets up the listening socket (`SO_REUSEADDR`, `bind`, `listen`), runs the `accept` loop, logs client connects/disconnects, and dispatches each client session to the `ThreadPool`.

### Request Flow

```text
Client TCP connection
  │
  ▼
Server::run()  ── accept() ──▶  Socket (RAII fd)
                                    │
                                    ▼
                        ThreadPool::enqueue(handle_client)
                                    │
                                    ▼
Worker thread: Socket::read_line() ──▶ CommandHandler::parse() ──▶ Command::execute(KVStore)
                                                                            │
                                    ┌───────────────────────────────────────┘
                                    ▼
                       Socket::send_all(response + "\n")
```

## Build and Run

### Prerequisites

- Linux (or WSL) with a C++17 compiler (`g++` or `clang++`)
- CMake 3.14+
- Internet access on first configure (for CMake `FetchContent` to download GoogleTest)

### Build

```bash
cmake -S . -B build
cmake --build build
```

### Run the Server

```bash
# Usage: ./build/kvstore_server [port] [num_threads]
# Defaults: port=8080, num_threads=4
./build/kvstore_server
```

Or specify a custom port and worker count:

```bash
./build/kvstore_server 6379 8
```

Stop the server gracefully at any time with `Ctrl+C`.

## Demo (Two Concurrent Clients)

Start the server in one terminal:

```bash
./build/kvstore_server
```

Open **Terminal 1** and **Terminal 2** at the same time using `nc` (`netcat`):

**Terminal 1:**
```text
$ nc localhost 8080
PING
PONG
SET greeting hello world
OK
SET lang C++17
OK
```

**Terminal 2** (while Terminal 1 is still connected):
```text
$ nc localhost 8080
GET greeting
hello world
GET lang
C++17
DEL lang
DELETED
GET lang
NOT_FOUND
QUIT
```

Back in **Terminal 1**:
```text
GET lang
NOT_FOUND
unknown_cmd
ERR unknown command 'unknown_cmd'
quit
```

## Running Tests

```bash
cd build
ctest --output-on-failure
```

Or run the test binary directly:

```bash
./build/kvstore_tests
```

## Design Decisions

- **Why a thread pool instead of spawning a thread per client?**
  Spawning an OS thread for every incoming connection does not scale: thread creation has memory/scheduler overhead, and thousands of concurrent clients can exhaust system resources. A fixed-size `ThreadPool` bounds resource usage and reuses existing worker threads across connections.
- **Why `std::mutex`?**
  `std::unordered_map` is not thread-safe for concurrent reads and writes (rehashing or simultaneous bucket mutations cause undefined behavior). Wrapping every map operation with `std::lock_guard<std::mutex>` provides simple, deadlock-free mutual exclusion with automatic unlock on scope exit.
- **Why RAII for sockets?**
  Raw POSIX file descriptors (`int`) are easy to leak on early returns or exceptions and dangerous to double-close. Wrapping the descriptor in `Socket` ties its lifetime to object scope (`~Socket()` calls `close()`), while deleting copy operations and implementing move semantics enforces unique ownership.
- **Why the Command pattern?**
  Separating parsing (`CommandHandler::parse`) and command objects (`SetCommand`, `GetCommand`, etc.) from socket I/O keeps networking and business logic decoupled. Each command is self-contained, easy to extend with new operations, and straightforward to unit test without spinning up TCP sockets.
