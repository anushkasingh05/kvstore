# Learning Guide: How `kvstore` Works

This guide explains the core systems and C++ concepts used in `kvstore` in plain language, followed by common interview questions and concise answers.

---

## 1. How the Thread Pool Works (Step by Step)

A thread pool keeps a fixed team of worker threads waiting for work instead of creating and destroying a new thread for every task.

1. **Startup (`ThreadPool` constructor)**:
   The pool spawns `N` worker threads (4 by default). Each worker immediately enters `worker_loop()`.
2. **Waiting for work**:
   Each worker locks `queue_mutex_` using a `std::unique_lock` and calls:
   ```cpp
   condition_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
   ```
   When the queue is empty and `stop_` is `false`, `wait()` **atomically unlocks the mutex and puts the thread to sleep** so it uses zero CPU.
3. **Submitting work (`enqueue`)**:
   When the server accepts a new client, the main thread locks `queue_mutex_`, pushes the client-handling lambda onto `tasks_`, unlocks, and calls `condition_.notify_one()`.
4. **Waking up and executing**:
   One sleeping worker wakes up, re-acquires `queue_mutex_`, checks the predicate (`!tasks_.empty()`), pops the task from the queue, **releases the lock**, and runs the task. Releasing the lock before running the task is crucial—otherwise other workers could not dequeue tasks in parallel.
5. **Clean shutdown (`~ThreadPool` destructor)**:
   When the server exits, `~ThreadPool()` locks `queue_mutex_`, sets `stop_ = true`, calls `condition_.notify_all()` to wake every worker, and calls `join()` on each thread. Workers finish any tasks already in the queue (`if (stop_ && tasks_.empty()) return;`) and exit cleanly.

---

## 2. Race Conditions and How `std::mutex` Prevents Them

### What is a race condition?
A **race condition** happens when two or more threads access shared data at the same time, at least one thread modifies it, and the result depends on the unpredictable timing of thread scheduling.

In `KVStore`, the shared data is a `std::unordered_map<std::string, std::string>`. If Thread A inserts a key (which might trigger a hash-table rehash and move buckets in memory) at the exact same moment Thread B reads or writes a key, the program can corrupt memory, return garbage, or crash.

### How `std::mutex` + `std::lock_guard` prevents it
A **mutex** (mutual exclusion lock) acts like a single key to a room: only one thread can hold the key at a time.

In `KVStore::set`, `get`, `del`, and `size`, we write:
```cpp
std::lock_guard<std::mutex> lock(mutex_);
```
- When a thread enters the function, `lock_guard` acquires `mutex_` (blocking if another thread currently holds it).
- When the function returns (or throws an exception), `lock_guard`'s destructor runs automatically and releases `mutex_`.
- Because every read and write goes through this single mutex, operations execute one at a time in a well-defined order, eliminating data races.

---

## 3. RAII and Move Semantics (Using `Socket`)

### What is RAII?
**RAII** stands for *Resource Acquisition Is Initialization*. It means:
- Acquire a resource (like a file descriptor, mutex lock, or heap memory) inside a constructor.
- Release that resource automatically inside the destructor.

In C, a socket is just an `int` file descriptor returned by `::socket()` or `::accept()`. If a function returns early or throws an exception before calling `::close(fd)`, the file descriptor leaks until the OS hits its open-file limit.

Our `Socket` class wraps `int fd_`:
- `Socket(int fd)` takes ownership of `fd`.
- `~Socket()` calls `close()`, which runs `::close(fd_)` if `fd_ >= 0`.
No matter how a `Socket` goes out of scope, the OS file descriptor is guaranteed to be closed.

### Why delete copying and use Move Semantics?
Suppose copying a `Socket` were allowed:
- `Socket a(fd);`
- `Socket b = a;`
Now **both** `a` and `b` hold the same `fd`. When `b` is destroyed, it closes `fd`. Then when `a` is destroyed, it calls `::close(fd)` a **second time** (and worse, the OS might have already reused that `fd` number for another connection!).

To prevent double-closing, `Socket` deletes copy construction and copy assignment:
```cpp
Socket(const Socket&) = delete;
Socket& operator=(const Socket&) = delete;
```

Instead, `Socket` implements **move semantics** (`Socket(Socket&& other)` and `operator=(Socket&& other)`):
- Moving transfers ownership of `fd_` from `other` into the new `Socket`.
- It sets `other.fd_ = -1` (an empty/invalid sentinel).
- When `other` is later destroyed, `other.close()` sees `fd_ < 0` and does nothing.

That lets us create `Socket client_socket(client_fd)` in `Server::run()` and safely transfer sole ownership into the worker thread.

---

## 4. How TCP Sockets Work

A TCP connection between a server and a client follows a classic POSIX lifecycle:

1. **`socket(AF_INET, SOCK_STREAM, 0)`**:
   Asks the OS kernel to create a communication endpoint (a file descriptor) for IPv4 (`AF_INET`) and reliable byte-stream TCP (`SOCK_STREAM`).
2. **`setsockopt(..., SO_REUSEADDR, ...)`**:
   Allows the server to re-bind to the same port immediately after restarting, even if old sockets are still in the `TIME_WAIT` state.
3. **`bind(fd, addr, len)`**:
   Associates the socket with a local IP address (`INADDR_ANY`, i.e., `0.0.0.0`) and TCP port (e.g., `8080`).
4. **`listen(fd, backlog)`**:
   Marks the socket as passive (listening for incoming connections) and tells the OS kernel to maintain a queue of pending connections waiting to be accepted.
5. **`accept(fd, client_addr, len)`**:
   Blocks until a client completes the TCP 3-way handshake, pops that connection off the kernel's queue, and returns a **brand-new file descriptor** dedicated to talking to that specific client (while the original listening socket keeps listening for other clients).
6. **`recv(fd, buf, len, 0)`**:
   Reads raw bytes sent by the client. Because TCP is a **byte stream** (not message-delimited), one `recv()` might return half a line or three lines at once—which is why `Socket::read_line()` buffers bytes until `\n`.
7. **`send(fd, buf, len, MSG_NOSIGNAL)`**:
   Writes bytes to the socket. `send()` is also allowed to write fewer bytes than requested (a **partial send**), so `Socket::send_all()` loops until all bytes are sent. `MSG_NOSIGNAL` prevents `SIGPIPE` from killing the server if the client disconnects mid-write.

---

## 5. 15 Likely Interview Questions & Short Answers

1. **Why did you use a thread pool instead of spawning a thread per client?**
   Creating an OS thread per connection has high memory and context-switching overhead and allows clients to exhaust system thread limits. A fixed-size thread pool bounds resource usage and reuses threads.

2. **What happens if more clients connect than there are worker threads in the pool?**
   Currently each task handles one client's entire session loop, so `N` workers can actively serve `N` concurrent clients while additional accepted sockets wait in the task queue until a worker frees up. To handle thousands of mostly idle connections with few threads, you would switch to an event loop (`epoll`).

3. **Why does `ThreadPool::worker_loop()` pass a lambda predicate to `condition_.wait()`?**
   To guard against **spurious wakeups** (the OS may wake a thread from `wait()` even if nobody called `notify_*`) and missed notifications if work arrived before `wait()` started.

4. **Why does `worker_loop()` run `task()` outside the `std::unique_lock` scope?**
   If the mutex stayed locked while executing a client session, only one worker could run at a time, completely defeating concurrency. Unlocking first lets other workers dequeue and execute tasks simultaneously.

5. **What is a spurious wakeup?**
   A phenomenon where `std::condition_variable::wait()` returns even though `notify_one()`/`notify_all()` was not called, or the condition is no longer true by the time the thread runs. Checking a predicate loop handles it safely.

6. **Why is `mutex_` marked `mutable` in `KVStore`?**
   `get()` and `size()` are logically read-only `const` methods, but locking a `std::mutex` modifies the mutex's internal state. Marking `mutex_` `mutable` allows `const` methods to lock it.

7. **Could you optimize `KVStore` reads with `std::shared_mutex`?**
   Yes. In C++17, `std::shared_mutex` with `std::shared_lock` for `get()`/`size()` and `std::unique_lock` for `set()`/`del()` allows multiple concurrent readers in read-heavy workloads.

8. **Why does `Socket` delete its copy constructor and copy assignment operator?**
   To enforce unique ownership of the POSIX file descriptor and prevent double-close bugs when two `Socket` destructors would otherwise call `::close()` on the same `fd`.

9. **What happens to a moved-from `Socket` object?**
   Its `fd_` is set to `-1` and its `read_buffer_` is moved out. It remains valid to destroy or assign to, and its destructor sees `fd_ < 0` so it does not close anything.

10. **Why did `Server` wrap the moved `Socket` in `std::make_shared` when calling `ThreadPool::enqueue`?**
    `ThreadPool::enqueue` stores tasks in `std::function<void()>`, which in C++17 requires the stored callable to be **CopyConstructible**. A lambda capturing a move-only `Socket` by value is move-only and wouldn't compile with `std::function`.

11. **Why is `Socket::read_line()` buffered instead of calling `recv()` 1 byte at a time?**
    Calling `recv()` 1 byte at a time requires a system call per character, which is very slow. Buffering in `read_buffer_` reads chunks up to 4 KB per syscall and correctly handles both partial packets and multiple commands arriving in a single TCP segment.

12. **Why does `Socket::send_all()` loop around `::send()`?**
    TCP `send()` can write fewer bytes than requested when kernel socket buffers are nearly full (or interrupted by `EINTR`). Looping until `total_sent == data.size()` ensures the full response is transmitted.

13. **What is `SO_REUSEADDR` and why do servers set it?**
    After a server exits, its closed TCP connections linger in `TIME_WAIT` for up to 1–2 minutes. Without `SO_REUSEADDR`, restarting the server on the same port fails with `EADDRINUSE`.

14. **Why does `Server::run()` use `poll()` with a short timeout before `accept()`?**
    A blocking `accept()` might not wake up cleanly across all edge cases when `running_` is set to `false`. Polling with a 200 ms timeout lets the accept loop (and idle client loops) observe `running_ == false` within 200 ms and shut down cleanly without forcing `close()` from another thread.

15. **Why did you use the Command design pattern for `CommandHandler`?**
    It decouples text protocol parsing from execution and networking. `CommandHandler` has zero socket dependencies, making it trivial to unit test edge cases (`\r\n`, case sensitivity, invalid args) and easy to add new commands like `KEYS` or `EXPIRE` later.
