#pragma once

#include "explorer/explorer.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace nova::explorer::detail
{

// Parses the fixed snapshot JSON/hex body and serialized snapshot bytes. The
// caller supplies an already bounded body; this function performs no I/O.
[[nodiscard]] std::optional<ExplorerSnapshot>
ParseRpcSnapshotBody(std::string_view body, std::size_t max_body_bytes,
                     const consensus::NetworkParams& network) noexcept;

} // namespace nova::explorer::detail
