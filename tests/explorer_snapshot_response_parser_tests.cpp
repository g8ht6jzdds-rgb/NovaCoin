#include "explorer/http_response_parser.hpp"
#include "explorer/snapshot_response_parser.hpp"

#include "consensus/network_params.hpp"
#include "primitives/serialization.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

namespace
{

using nova::consensus::NetworkParams;
using nova::explorer::detail::ParseRpcSnapshotBody;
using nova::primitives::BinaryWriter;

[[nodiscard]] std::string Hex(const std::span<const std::uint8_t> bytes)
{
    constexpr std::string_view kDigits{"0123456789abcdef"};
    std::string result;
    result.reserve(bytes.size() * 2U);
    for (const auto byte : bytes) {
        result.push_back(kDigits[byte >> 4U]);
        result.push_back(kDigits[byte & 0x0fU]);
    }
    return result;
}

[[nodiscard]] std::vector<std::uint8_t>
SnapshotBytes(const NetworkParams& network, const std::uint32_t version = 1U,
              const std::uint32_t height = 0U, const bool include_genesis = true,
              const bool corrupt_genesis_hash = false, const bool trailing_byte = false)
{
    BinaryWriter snapshot;
    if (!snapshot.WriteU32(version) || !snapshot.WriteCompactSize(include_genesis ? 1U : 0U)) {
        return {};
    }
    if (include_genesis) {
        BinaryWriter block;
        if (!network.genesis_block.Serialize(block, network.block_limits)) {
            return {};
        }
        auto encoded_block = std::vector<std::uint8_t>{block.bytes().begin(), block.bytes().end()};
        if (corrupt_genesis_hash) {
            encoded_block[0] ^= 1U;
        }
        if (!snapshot.WriteU32(height) ||
            !snapshot.WriteBytes(encoded_block, network.block_limits.max_serialized_size)) {
            return {};
        }
    }
    if (trailing_byte && !snapshot.WriteU8(0U)) {
        return {};
    }
    return std::vector<std::uint8_t>{snapshot.bytes().begin(), snapshot.bytes().end()};
}

[[nodiscard]] std::string SnapshotBody(const std::span<const std::uint8_t> bytes)
{
    return "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"encoding\":\"nova-snapshot-v1\",\"data\":"
           "\"" +
           Hex(bytes) + "\"}}";
}

TEST(ExplorerSnapshotResponseParser, AcceptsBoundedRegtestGenesisAndEmptySnapshot)
{
    const auto& network = nova::consensus::RegtestNetworkParams();
    const auto bytes = SnapshotBytes(network);
    const auto body = SnapshotBody(bytes);
    const auto parsed = ParseRpcSnapshotBody(body, body.size(), network);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->network, network.id);
    EXPECT_EQ(parsed->target_spacing_seconds, network.difficulty.target_spacing_seconds);
    ASSERT_EQ(parsed->active_blocks.size(), 1U);
    EXPECT_EQ(parsed->active_blocks.front().height, 0U);
    EXPECT_EQ(parsed->active_blocks.front().hash, network.genesis_hash);

    BinaryWriter actual;
    ASSERT_TRUE(parsed->active_blocks.front().block.Serialize(actual, network.block_limits));
    BinaryWriter expected;
    ASSERT_TRUE(network.genesis_block.Serialize(expected, network.block_limits));
    EXPECT_EQ(Hex(actual.bytes()), Hex(expected.bytes()));
    EXPECT_FALSE(ParseRpcSnapshotBody(body, body.size() - 1U, network).has_value());

    const auto empty_bytes = SnapshotBytes(network, 1U, 0U, false);
    const auto empty = ParseRpcSnapshotBody(SnapshotBody(empty_bytes), body.size(), network);
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->active_blocks.empty());
}

TEST(ExplorerSnapshotResponseParser, RejectsMalformedHexAndEnvelope)
{
    const auto& network = nova::consensus::RegtestNetworkParams();
    for (const auto& body : {std::string{}, std::string{"{}"},
                             std::string{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"encoding\":"
                                         "\"nova-snapshot-v1\",\"data\":\"0\"}}"},
                             std::string{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"encoding\":"
                                         "\"nova-snapshot-v1\",\"data\":\"0g\"}}"},
                             std::string{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"encoding\":"
                                         "\"nova-snapshot-v1\",\"data\":\"00\"}} trailing"}}) {
        EXPECT_FALSE(ParseRpcSnapshotBody(body, 4'096U, network).has_value());
    }
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(std::span<const std::uint8_t>{}), 0U, network)
                     .has_value());
}

TEST(ExplorerSnapshotResponseParser, RejectsMalformedSerializedSnapshotAndGenesisIdentity)
{
    const auto& network = nova::consensus::RegtestNetworkParams();
    const auto wrong_version = SnapshotBytes(network, 2U, 0U, false);
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(wrong_version), 4'096U, network).has_value());
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(SnapshotBytes(network, 1U, 1U)), 4'096U, network)
                     .has_value());
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(SnapshotBytes(network, 1U, 0U, true, true)),
                                      4'096U, network)
                     .has_value());
    EXPECT_FALSE(
        ParseRpcSnapshotBody(SnapshotBody(SnapshotBytes(network, 1U, 0U, true, false, true)),
                             4'096U, network)
            .has_value());

    const std::array<std::uint8_t, 7U> noncanonical_count{1U, 0U, 0U, 0U, 0xfdU, 0U, 0U};
    EXPECT_FALSE(
        ParseRpcSnapshotBody(SnapshotBody(noncanonical_count), 4'096U, network).has_value());

    const auto valid_bytes = SnapshotBytes(network);
    auto truncated = valid_bytes;
    truncated.pop_back();
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(truncated), 4'096U, network).has_value());

    const std::array<std::uint8_t, 9U> impossible_count{1U,    0U,    0U,    0U,   0xfeU,
                                                        0x41U, 0x42U, 0x0fU, 0x00U};
    EXPECT_FALSE(ParseRpcSnapshotBody(SnapshotBody(impossible_count), 4'096U, network).has_value());

    BinaryWriter many_empty_records;
    ASSERT_TRUE(many_empty_records.WriteU32(1U));
    ASSERT_TRUE(many_empty_records.WriteCompactSize(800U));
    for (std::uint32_t height = 0U; height < 800U; ++height) {
        ASSERT_TRUE(many_empty_records.WriteU32(height));
        ASSERT_TRUE(many_empty_records.WriteCompactSize(0U));
    }
    const auto malformed_many_records = SnapshotBody(many_empty_records.bytes());
    EXPECT_FALSE(
        ParseRpcSnapshotBody(malformed_many_records, malformed_many_records.size(), network)
            .has_value());
}

} // namespace
