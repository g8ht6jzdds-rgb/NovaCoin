#include "explorer/http_response_parser.hpp"
#include "explorer/snapshot_response_parser.hpp"

#include "consensus/network_params.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size)
{
    constexpr std::size_t kMaximumFuzzInputBytes = 16'384U;
    if (size > kMaximumFuzzInputBytes) {
        return 0;
    }
    const char* bytes = size == 0U ? "" : reinterpret_cast<const char*>(data);
    const std::string_view response{bytes, size};
    const auto& network = nova::consensus::RegtestNetworkParams();
    const auto body = nova::explorer::detail::ParseRpcSnapshotHttpResponse(
        response, nova::explorer::detail::kExplorerRpcSnapshotMaxResponseBytes);
    if (!body.has_value()) {
        return 0;
    }
    const auto parsed = nova::explorer::detail::ParseRpcSnapshotBody(
        *body, nova::explorer::detail::kExplorerRpcSnapshotMaxResponseBytes, network);
    if (parsed.has_value() &&
        (parsed->network != network.id ||
         parsed->target_spacing_seconds != network.difficulty.target_spacing_seconds ||
         (!parsed->active_blocks.empty() &&
          (parsed->active_blocks.front().height != 0U ||
           parsed->active_blocks.front().hash != network.genesis_hash)))) {
        std::abort();
    }
    return 0;
}
