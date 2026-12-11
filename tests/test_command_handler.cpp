#include "kvstore/CommandHandler.hpp"
#include "kvstore/KVStore.hpp"

#include <gtest/gtest.h>
#include <string>

namespace {

TEST(CommandHandlerTest, PingCommand) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);

    bool should_quit = false;
    EXPECT_EQ(handler.handle("PING", should_quit), "PONG\n");
    EXPECT_FALSE(should_quit);
}

TEST(CommandHandlerTest, SetGetDelCommands) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    EXPECT_EQ(handler.handle("SET user alice", should_quit), "OK\n");
    EXPECT_FALSE(should_quit);

    EXPECT_EQ(handler.handle("GET user", should_quit), "alice\n");
    EXPECT_EQ(handler.handle("GET missing", should_quit), "NOT_FOUND\n");

    EXPECT_EQ(handler.handle("DEL user", should_quit), "DELETED\n");
    EXPECT_EQ(handler.handle("DEL user", should_quit), "NOT_FOUND\n");
    EXPECT_EQ(handler.handle("GET user", should_quit), "NOT_FOUND\n");
}

TEST(CommandHandlerTest, ValuesContainingSpaces) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    EXPECT_EQ(handler.handle("SET greeting hello world from kvstore!", should_quit), "OK\n");
    EXPECT_EQ(handler.handle("GET greeting", should_quit), "hello world from kvstore!\n");
}

TEST(CommandHandlerTest, CaseInsensitiveCommands) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    EXPECT_EQ(handler.handle("ping", should_quit), "PONG\n");
    EXPECT_EQ(handler.handle("sEt KeyOne Value One", should_quit), "OK\n");
    EXPECT_EQ(handler.handle("get KeyOne", should_quit), "Value One\n");
    EXPECT_EQ(handler.handle("dEl KeyOne", should_quit), "DELETED\n");
}

TEST(CommandHandlerTest, HandlesCrLfLineEndings) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    EXPECT_EQ(handler.handle("PING\r\n", should_quit), "PONG\n");
    EXPECT_EQ(handler.handle("SET city New York\r\n", should_quit), "OK\n");
    EXPECT_EQ(handler.handle("GET city\r\n", should_quit), "New York\n");
    EXPECT_EQ(handler.handle("DEL city\r\n", should_quit), "DELETED\n");
}

TEST(CommandHandlerTest, QuitSetsShouldQuit) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    EXPECT_EQ(handler.handle("quit\r\n", should_quit), "");
    EXPECT_TRUE(should_quit);
}

TEST(CommandHandlerTest, UnknownAndMalformedCommandsReturnErr) {
    kvstore::KVStore store;
    kvstore::CommandHandler handler(store);
    bool should_quit = false;

    auto starts_with_err = [](const std::string& resp) {
        return resp.rfind("ERR ", 0) == 0 && resp.back() == '\n';
    };

    EXPECT_TRUE(starts_with_err(handler.handle("FOOBAR", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("   \r\n", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("SET", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("SET onlykey", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("SET onlykey   ", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("GET", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("GET key1 extra", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("DEL", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("DEL key1 extra", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("PING extra", should_quit)));
    EXPECT_TRUE(starts_with_err(handler.handle("QUIT extra", should_quit)));
    EXPECT_FALSE(should_quit);
}

TEST(CommandHandlerTest, ParseReturnsConcreteCommandsOrNullptr) {
    kvstore::KVStore store;
    std::string error;

    auto cmd = kvstore::CommandHandler::parse("SET k v with spaces", error);
    ASSERT_NE(cmd, nullptr);
    EXPECT_TRUE(error.empty());
    EXPECT_EQ(cmd->execute(store), "OK");

    auto bad = kvstore::CommandHandler::parse("NOPE", error);
    EXPECT_EQ(bad, nullptr);
    EXPECT_EQ(error.rfind("ERR ", 0), 0U);
}

} // namespace
