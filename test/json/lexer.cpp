#include <gtest/gtest.h>

#include <array>
#include <string>

#include <wjr/json/lexer.hpp>

TEST(json, lexer_partial_token_groups) {
    // Remaining slots of a speculative group must not affect the following block.
    for (unsigned n = 0; n <= 64; ++n) {
        SCOPED_TRACE(n);
        const auto input = std::string(64 - n, ' ') + std::string(n, '[') + "[]";
        wjr::json::lexer lexer(input);
        std::array<uint32_t, 192> tokens{};
        ASSERT_EQ(lexer.read(tokens.data(), 128), n + 2);
        for (unsigned i = 0; i < n + 2; ++i) {
            EXPECT_EQ(tokens[i], 64 - n + i);
        }
    }
}

TEST(json, lexer_short_array) {
    wjr::json::lexer lexer("[]");
    std::array<uint32_t, 128> tokens{};
    ASSERT_EQ(lexer.read(tokens.data(), 64), 2u);
    EXPECT_EQ(tokens[0], 0u);
    EXPECT_EQ(tokens[1], 1u);
}

TEST(json, lexer_refill_threshold) {
    constexpr uint32_t guard = UINT32_MAX;
    const auto input = std::string(64, '[') + std::string(64, ']') + "[]";
    wjr::json::lexer lexer(input);
    std::array<uint32_t, 64 + 64 + 1> tokens;
    tokens.fill(guard);
    ASSERT_EQ(lexer.read(tokens.data(), 64), 128u);
    for (unsigned i = 0; i < 128; ++i) {
        EXPECT_EQ(tokens[i], i);
    }
    EXPECT_EQ(tokens.back(), guard);
    ASSERT_EQ(lexer.read(tokens.data(), 0), 2u);
    EXPECT_EQ(tokens[0], 128u);
    EXPECT_EQ(tokens[1], 129u);
    EXPECT_EQ(lexer.read(tokens.data(), 0), 0u);
}
