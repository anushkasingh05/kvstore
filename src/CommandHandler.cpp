#include "kvstore/CommandHandler.hpp"

#include <cctype>
#include <utility>

namespace kvstore {

SetCommand::SetCommand(std::string key, std::string value)
    : key_(std::move(key)), value_(std::move(value)) {}

std::string SetCommand::execute(KVStore& store) const {
    store.set(key_, value_);
    return "OK";
}

GetCommand::GetCommand(std::string key) : key_(std::move(key)) {}

std::string GetCommand::execute(KVStore& store) const {
    const auto value = store.get(key_);
    return value.has_value() ? *value : "NOT_FOUND";
}

DelCommand::DelCommand(std::string key) : key_(std::move(key)) {}

std::string DelCommand::execute(KVStore& store) const {
    return store.del(key_) ? "DELETED" : "NOT_FOUND";
}

std::string PingCommand::execute(KVStore& /*store*/) const {
    return "PONG";
}

std::string QuitCommand::execute(KVStore& /*store*/) const {
    return "";
}

CommandHandler::CommandHandler(KVStore& store) : store_(store) {}

std::unique_ptr<Command> CommandHandler::parse(const std::string& line, std::string& error_out) {
    error_out.clear();

    // Trim trailing CR/LF characters so telnet (\r\n) and Unix (\n) work identically.
    std::string trimmed = line;
    while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) {
        trimmed.pop_back();
    }

    const std::size_t cmd_start = trimmed.find_first_not_of(" \t");
    if (cmd_start == std::string::npos) {
        error_out = "ERR empty command";
        return nullptr;
    }

    const std::size_t cmd_end = trimmed.find_first_of(" \t", cmd_start);
    const std::string raw_verb = (cmd_end == std::string::npos)
                                     ? trimmed.substr(cmd_start)
                                     : trimmed.substr(cmd_start, cmd_end - cmd_start);

    // Commands are case-insensitive.
    std::string verb = raw_verb;
    for (char& ch : verb) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }

    const std::size_t arg_start = (cmd_end == std::string::npos)
                                      ? std::string::npos
                                      : trimmed.find_first_not_of(" \t", cmd_end);

    if (verb == "PING") {
        if (arg_start != std::string::npos) {
            error_out = "ERR wrong number of arguments for 'PING' command";
            return nullptr;
        }
        return std::make_unique<PingCommand>();
    }

    if (verb == "QUIT") {
        if (arg_start != std::string::npos) {
            error_out = "ERR wrong number of arguments for 'QUIT' command";
            return nullptr;
        }
        return std::make_unique<QuitCommand>();
    }

    if (verb == "GET" || verb == "DEL") {
        if (arg_start == std::string::npos) {
            error_out = "ERR wrong number of arguments for '" + verb + "' command";
            return nullptr;
        }
        const std::size_t key_end = trimmed.find_first_of(" \t", arg_start);
        std::string key = (key_end == std::string::npos)
                              ? trimmed.substr(arg_start)
                              : trimmed.substr(arg_start, key_end - arg_start);

        if (key_end != std::string::npos &&
            trimmed.find_first_not_of(" \t", key_end) != std::string::npos) {
            error_out = "ERR wrong number of arguments for '" + verb + "' command";
            return nullptr;
        }

        if (verb == "GET") {
            return std::make_unique<GetCommand>(std::move(key));
        }
        return std::make_unique<DelCommand>(std::move(key));
    }

    if (verb == "SET") {
        if (arg_start == std::string::npos) {
            error_out = "ERR wrong number of arguments for 'SET' command";
            return nullptr;
        }
        const std::size_t key_end = trimmed.find_first_of(" \t", arg_start);
        if (key_end == std::string::npos) {
            error_out = "ERR wrong number of arguments for 'SET' command";
            return nullptr;
        }
        std::string key = trimmed.substr(arg_start, key_end - arg_start);

        const std::size_t val_start = trimmed.find_first_not_of(" \t", key_end);
        if (val_start == std::string::npos) {
            error_out = "ERR wrong number of arguments for 'SET' command";
            return nullptr;
        }
        // Value is everything after the key, including spaces.
        std::string value = trimmed.substr(val_start);
        return std::make_unique<SetCommand>(std::move(key), std::move(value));
    }

    error_out = "ERR unknown command '" + raw_verb + "'";
    return nullptr;
}

std::string CommandHandler::handle(const std::string& line, bool& should_quit) {
    should_quit = false;
    std::string error_out;
    std::unique_ptr<Command> cmd = parse(line, error_out);
    if (!cmd) {
        return error_out + "\n";
    }
    if (cmd->should_quit()) {
        should_quit = true;
        return "";
    }
    return cmd->execute(store_) + "\n";
}

} // namespace kvstore
