#include "explorer/snapshot_response_parser.hpp"

#include "explorer/http_response_parser.hpp"
#include "primitives/serialization.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace nova::explorer::detail
{
namespace
{

constexpr std::uint32_t kSnapshotVersion = 1U;
constexpr std::uint64_t kMaximumSnapshotBlocks = 1'000'000U;

[[nodiscard]] std::optional<std::vector<std::uint8_t>> DecodeHex(const std::string_view encoded,
                                                                 const std::size_t maximum) noexcept
{
    if (encoded.empty() || (encoded.size() % 2U) != 0U || encoded.size() / 2U > maximum) {
        return std::nullopt;
    }
    try {
        std::vector<std::uint8_t> result;
        result.reserve(encoded.size() / 2U);
        const auto nibble = [](const char character) -> std::optional<std::uint8_t> {
            if (character >= '0' && character <= '9') {
                return static_cast<std::uint8_t>(character - '0');
            }
            if (character >= 'a' && character <= 'f') {
                return static_cast<std::uint8_t>(character - 'a' + 10);
            }
            return character >= 'A' && character <= 'F'
                       ? std::optional<std::uint8_t>{static_cast<std::uint8_t>(character - 'A' +
                                                                               10)}
                       : std::nullopt;
        };
        for (std::size_t index = 0U; index < encoded.size(); index += 2U) {
            const auto high = nibble(encoded[index]);
            const auto low = nibble(encoded[index + 1U]);
            if (!high.has_value() || !low.has_value()) {
                return std::nullopt;
            }
            result.push_back(static_cast<std::uint8_t>((*high << 4U) | *low));
        }
        return result;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace

std::optional<ExplorerSnapshot>
ParseRpcSnapshotBody(const std::string_view body, const std::size_t max_body_bytes,
                     const consensus::NetworkParams& network) noexcept
{
    if (max_body_bytes == 0U || body.size() > max_body_bytes) {
        return std::nullopt;
    }
    try {
        const auto encoded = ExtractRpcSnapshotHex(body, max_body_bytes);
        const auto bytes = encoded.has_value() ? DecodeHex(*encoded, max_body_bytes) : std::nullopt;
        if (!bytes.has_value()) {
            return std::nullopt;
        }

        primitives::BinaryReader reader{*bytes};
        const auto version = reader.ReadU32();
        const auto count = reader.ReadCompactSize(kMaximumSnapshotBlocks);
        if (!version.has_value() || *version != kSnapshotVersion || !count.has_value()) {
            return std::nullopt;
        }
        // Every record contains at least its four-byte height and a one-byte
        // compact block length. Reject impossible counts before reserving.
        if (*count > static_cast<std::uint64_t>(reader.remaining() / 5U) ||
            *count > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
            return std::nullopt;
        }
        ExplorerSnapshot snapshot{network.id,
                                  network.difficulty.target_spacing_seconds,
                                  network.pow,
                                  network.block_limits,
                                  {}};
        // Do not reserve from an untrusted record count. Grow only after each
        // block has been completely deserialized and accepted by this parser.
        for (std::uint64_t index = 0U; index < *count; ++index) {
            const auto height = reader.ReadU32();
            const auto encoded_block = reader.ReadBytes(network.block_limits.max_serialized_size);
            const auto block =
                encoded_block.has_value()
                    ? primitives::Block::Deserialize(*encoded_block, network.block_limits)
                    : std::nullopt;
            const auto hash =
                block.has_value() ? primitives::ComputeBlockHash(block->header) : std::nullopt;
            if (!height.has_value() || !block.has_value() || !hash.has_value()) {
                return std::nullopt;
            }
            if (index == 0U && (*height != 0U || *hash != network.genesis_hash)) {
                return std::nullopt;
            }
            snapshot.active_blocks.push_back(ExplorerBlock{*height, *hash, *block});
        }
        return reader.RequireEnd() ? std::optional<ExplorerSnapshot>{std::move(snapshot)}
                                   : std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace nova::explorer::detail
