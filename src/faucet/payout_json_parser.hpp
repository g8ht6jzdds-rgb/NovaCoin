#pragma once

#include "primitives/transaction.hpp"

#include <optional>
#include <string_view>

namespace nova::faucet::detail
{

struct ParsedPayoutJson final {
    std::string_view address;
    primitives::Amount amount{};
};

// Parses only the faucet's existing canonical payout-object grammar. This is
// intentionally separate from network/body bounds and payout authorization.
[[nodiscard]] std::optional<ParsedPayoutJson> ParsePayoutJson(std::string_view input) noexcept;

} // namespace nova::faucet::detail
