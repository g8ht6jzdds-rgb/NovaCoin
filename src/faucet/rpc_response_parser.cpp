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

[[nodiscard]] bool IsTokenCharacter(const unsigned char character) noexcept
{
    constexpr std::string_view kPunctuation{"!#$%&'*+-.^_`|~"};
    return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'z') ||
           (character >= 'A' && character <= 'Z') ||
           kPunctuation.find(static_cast<char>(character)) != std::string_view::npos;
}

[[nodiscard]] bool IsFieldValueCharacter(const unsigned char character) noexcept
{
    return character == '\t' || (character >= 0x20U && character != 0x7FU);
}

[[nodiscard]] std::optional<std::size_t> ContentLength(const std::string_view headers) noexcept
{
    constexpr std::string_view kContentLength{"content-length"};
    constexpr std::string_view kTransferEncoding{"transfer-encoding"};
    std::optional<std::size_t> result;
    const auto status_line_end = headers.find("\r\n");
    if (status_line_end == std::string_view::npos) {
        return std::nullopt;
    }
    for (const auto character : headers.substr(0U, status_line_end)) {
        if (!IsFieldValueCharacter(static_cast<unsigned char>(character))) {
            return std::nullopt;
        }
    }
    std::size_t position = status_line_end + 2U;
    while (position < headers.size()) {
        const auto line_end = headers.find("\r\n", position);
        const auto end = line_end == std::string_view::npos ? headers.size() : line_end;
        const auto line = headers.substr(position, end - position);
        const auto colon = line.find(':');
        if (line.empty() || line.front() == ' ' || line.front() == '\t' ||
            colon == std::string_view::npos || colon == 0U) {
            return std::nullopt;
        }
        const auto field_name = line.substr(0U, colon);
        for (const auto character : field_name) {
            if (!IsTokenCharacter(static_cast<unsigned char>(character))) {
                return std::nullopt;
            }
        }
        for (const auto character : line.substr(colon + 1U)) {
            if (!IsFieldValueCharacter(static_cast<unsigned char>(character))) {
                return std::nullopt;
            }
        }
        std::string lower;
        lower.reserve(line.size());
        for (const auto character : line) {
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
        }
        const auto lower_name = std::string_view{lower}.substr(0U, colon);
        if (lower_name == kTransferEncoding) {
            // This parser supports only Content-Length framing. Reject obsolete
            // folded headers and transfer codings instead of interpreting an
            // ambiguous response body as a payout transaction identifier.
            return std::nullopt;
        }
        if (lower_name == kContentLength) {
            if (result.has_value()) {
                return std::nullopt;
            }
            auto value = std::string_view{lower}.substr(colon + 1U);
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
