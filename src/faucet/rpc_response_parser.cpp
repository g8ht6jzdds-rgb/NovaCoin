#include "faucet/rpc_response_parser.hpp"

#include <cctype>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace nova::faucet::detail
{
namespace
{

[[nodiscard]] std::optional<std::size_t> ContentLength(const std::string_view headers) noexcept
{
    constexpr std::string_view kName{"content-length:"};
    std::optional<std::size_t> result;
    std::size_t position{};
    while (position < headers.size()) {
        const auto line_end = headers.find("\r\n", position);
        const auto end = line_end == std::string_view::npos ? headers.size() : line_end;
        const auto line = headers.substr(position, end - position);
        std::string lower;
        lower.reserve(line.size());
        for (const auto character : line) {
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
        }
        if (lower.starts_with(kName)) {
            if (result.has_value()) {
                return std::nullopt;
            }
            auto value = std::string_view{lower}.substr(kName.size());
            while (!value.empty() && value.front() == ' ') {
                value.remove_prefix(1U);
            }
            if (value.empty()) {
                return std::nullopt;
            }
            std::size_t parsed{};
            for (const auto character : value) {
                if (character < '0' || character > '9' ||
                    parsed > ((std::numeric_limits<std::size_t>::max)() - 9U) / 10U) {
                    return std::nullopt;
                }
                parsed = parsed * 10U + static_cast<std::size_t>(character - '0');
            }
            result = parsed;
        }
        if (line_end == std::string_view::npos) {
            break;
        }
        position = line_end + 2U;
    }
    return result;
}

[[nodiscard]] std::optional<crypto::Hash256> TransactionId(const std::string_view response) noexcept
{
    constexpr std::string_view kPrefix{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\""};
    if (!response.starts_with(kPrefix) || !response.ends_with("\"}")) {
        return std::nullopt;
    }
    const auto encoded = response.substr(kPrefix.size(), response.size() - kPrefix.size() - 2U);
    return crypto::Hash256::FromHex(encoded);
}

} // namespace

std::optional<crypto::Hash256>
ParsePayoutRpcHttpResponse(const std::string_view response,
                           const std::size_t maximum_response_bytes) noexcept
{
    if (response.size() > maximum_response_bytes) {
        return std::nullopt;
    }
    const auto headers_end = response.find("\r\n\r\n");
    if (headers_end == std::string_view::npos || !response.starts_with("HTTP/1.1 200 ")) {
        return std::nullopt;
    }
    const auto length = ContentLength(response.substr(0U, headers_end));
    const auto body_offset = headers_end + 4U;
    if (!length.has_value() || *length > maximum_response_bytes ||
        *length != response.size() - body_offset) {
        return std::nullopt;
    }
    return TransactionId(response.substr(body_offset));
}

} // namespace nova::faucet::detail
