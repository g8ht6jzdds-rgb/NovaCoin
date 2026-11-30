#include "faucet/payout_json_parser.hpp"

#include <charconv>
#include <cstddef>
#include <string_view>

namespace nova::faucet::detail
{
namespace
{

[[nodiscard]] std::optional<std::string_view> StringValue(const std::string_view input,
                                                          std::size_t& position) noexcept
{
    if (position >= input.size() || input[position] != '"') {
        return std::nullopt;
    }
    const auto begin = ++position;
    while (position < input.size() && input[position] != '"') {
        const auto character = static_cast<unsigned char>(input[position]);
        if (character < 0x20U || input[position] == '\\') {
            return std::nullopt;
        }
        ++position;
    }
    if (position == input.size()) {
        return std::nullopt;
    }
    const auto value = input.substr(begin, position - begin);
    ++position;
    return value;
}

[[nodiscard]] std::optional<primitives::Amount> AmountValue(const std::string_view input,
                                                            std::size_t& position) noexcept
{
    const auto begin = position;
    if (position < input.size() && input[position] == '-') {
        ++position;
    }
    const auto digits_begin = position;
    while (position < input.size() && input[position] >= '0' && input[position] <= '9') {
        ++position;
    }
    if (digits_begin == position || (position - digits_begin > 1U && input[digits_begin] == '0')) {
        return std::nullopt;
    }
    primitives::Amount result{};
    const auto parsed = std::from_chars(input.data() + begin, input.data() + position, result);
    if (parsed.ec != std::errc{} || parsed.ptr != input.data() + position) {
        return std::nullopt;
    }
    return result;
}

} // namespace

// Deliberately accepts only the existing strict object, with fixed field order
// and no whitespace or escape decoding:
// {"address":"...","amount":<signed integer>}.
std::optional<ParsedPayoutJson> ParsePayoutJson(const std::string_view input) noexcept
{
    constexpr std::string_view kAddress{"{\"address\":"};
    constexpr std::string_view kAmount{",\"amount\":"};
    if (!input.starts_with(kAddress)) {
        return std::nullopt;
    }
    std::size_t position = kAddress.size();
    const auto address = StringValue(input, position);
    if (!address.has_value() || !input.substr(position).starts_with(kAmount)) {
        return std::nullopt;
    }
    position += kAmount.size();
    const auto amount = AmountValue(input, position);
    if (!amount.has_value() || position + 1U != input.size() || input[position] != '}') {
        return std::nullopt;
    }
    return ParsedPayoutJson{*address, *amount};
}

} // namespace nova::faucet::detail
