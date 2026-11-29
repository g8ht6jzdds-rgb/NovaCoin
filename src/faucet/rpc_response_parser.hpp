#pragma once

#include "crypto/crypto.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace nova::faucet::detail
{

// Parses the bounded HTTP/JSON-RPC response accepted by the faucet's local RPC client.
// This does not perform transport I/O or interpret payout authorization.
[[nodiscard]] std::optional<crypto::Hash256>
ParsePayoutRpcHttpResponse(std::string_view response,
                           std::size_t maximum_response_bytes) noexcept;

} // namespace nova::faucet::detail
