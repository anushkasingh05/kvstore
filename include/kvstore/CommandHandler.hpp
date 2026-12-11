#pragma once

#include "kvstore/KVStore.hpp"

#include <memory>
#include <string>

namespace kvstore {

/**
 * Abstract Command base class (Command pattern).
 * Each concrete command encapsulates an operation against KVStore.
 */
class Command {
public:
    virtual ~Command() = default;

    // Execute the command against the store and return the protocol response (without '\n').
    virtual std::string execute(KVStore& store) const = 0;

    // Returns true for QUIT so the server knows to close this client's connection.
    virtual bool should_quit() const noexcept { return false; }
};

class SetCommand : public Command {
public:
    SetCommand(std::string key, std::string value);
    std::string execute(KVStore& store) const override;

private:
    std::string key_;
    std::string value_;
};

class GetCommand : public Command {
public:
    explicit GetCommand(std::string key);
    std::string execute(KVStore& store) const override;

private:
    std::string key_;
};

class DelCommand : public Command {
public:
    explicit DelCommand(std::string key);
    std::string execute(KVStore& store) const override;

private:
    std::string key_;
};

class PingCommand : public Command {
public:
    std::string execute(KVStore& store) const override;
};

class QuitCommand : public Command {
public:
    std::string execute(KVStore& store) const override;
    bool should_quit() const noexcept override { return true; }
};

/**
 * Pure-logic command parser and dispatcher (independent of sockets).
 * Parses raw text lines (handling \n and \r\n, case-insensitive commands)
 * into Command objects or descriptive ERR messages.
 */
class CommandHandler {
public:
    explicit CommandHandler(KVStore& store);

    // Parse a raw input line into a Command object.
    // On syntax/argument error, returns nullptr and populates error_out ("ERR <reason>").
    static std::unique_ptr<Command> parse(const std::string& line, std::string& error_out);

    // Parse and execute a raw line against the store, returning the '\n'-terminated
    // response (or empty string on QUIT, setting should_quit to true).
    std::string handle(const std::string& line, bool& should_quit);

private:
    KVStore& store_;
};

} // namespace kvstore
