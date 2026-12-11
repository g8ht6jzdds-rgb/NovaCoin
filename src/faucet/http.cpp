#include "faucet/http.hpp"
#include "faucet/payout_json_parser.hpp"

#include <new>
#include <string>
#include <string_view>
#include <utility>

namespace nova::faucet
{
namespace
{

[[nodiscard]] bool IsLoopback(const std::string_view address) noexcept
{
    return address == "127.0.0.1" || address == "::1";
}

[[nodiscard]] FaucetHttpResponse Error(const std::uint16_t status, const std::string_view message)
{
    return {status, "application/json", "{\"error\":\"" + std::string{message} + "\"}"};
}

[[nodiscard]] std::string Hex(const crypto::Hash256& hash)
{
    constexpr std::string_view digits{"0123456789abcdef"};
    std::string result;
    result.reserve(crypto::Hash256::kSize * 2U);
    for (const auto byte : hash.bytes()) {
        result.push_back(digits[byte >> 4U]);
        result.push_back(digits[byte & 0x0FU]);
    }
    return result;
}

[[nodiscard]] std::string ErrorName(const FaucetError error) noexcept
{
    switch (error) {
    case FaucetError::kNone:
        return "none";
    case FaucetError::kDisabled:
        return "disabled";
    case FaucetError::kWrongNetworkAddress:
        return "wrong_network_address";
    case FaucetError::kRateLimited:
        return "rate_limited";
    case FaucetError::kPayoutFailure:
        return "payout_failed";
    case FaucetError::kAuditFailure:
        return "audit_failed";
    case FaucetError::kAllocationFailure:
        return "allocation_failure";
    case FaucetError::kInvalidConfiguration:
    case FaucetError::kInvalidRequest:
        return "invalid_request";
    }
    return "invalid_request";
}

[[nodiscard]] std::uint16_t StatusFor(const FaucetError error) noexcept
{
    switch (error) {
    case FaucetError::kNone:
        return 200U;
    case FaucetError::kDisabled:
        return 503U;
    case FaucetError::kRateLimited:
        return 429U;
    case FaucetError::kPayoutFailure:
    case FaucetError::kAuditFailure:
    case FaucetError::kAllocationFailure:
        return 503U;
    case FaucetError::kInvalidConfiguration:
    case FaucetError::kInvalidRequest:
    case FaucetError::kWrongNetworkAddress:
        return 400U;
    }
    return 400U;
}

} // namespace

FaucetHttpService::FaucetHttpService(FaucetHttpConfig config, FaucetService& service) noexcept
    : config_(std::move(config)), service_(service)
{
}

std::unique_ptr<FaucetHttpService> FaucetHttpService::Create(FaucetHttpConfig config,
                                                             FaucetService& service) noexcept
{
    if (!IsLoopback(config.bind_address) || config.limits.max_body_bytes == 0U ||
        config.limits.max_source_identifier_bytes == 0U) {
        return nullptr;
    }
    try {
        return std::unique_ptr<FaucetHttpService>{
            new FaucetHttpService{std::move(config), service}};
    } catch (...) {
        return nullptr;
    }
}

FaucetHttpResponse FaucetHttpService::Handle(const FaucetHttpRequest& request) noexcept
{
    try {
        if (request.method != "POST") {
            return Error(405U, "method_not_allowed");
        }
        if (request.target != "/api/v1/request" || request.body.empty() ||
            request.body.size() > config_.limits.max_body_bytes ||
            request.source_identifier.empty() ||
            request.source_identifier.size() > config_.limits.max_source_identifier_bytes) {
            return Error(400U, "malformed_request");
        }
        const auto payout = detail::ParsePayoutJson(request.body);
        if (!payout.has_value()) {
            return Error(400U, "malformed_request");
        }
        const auto result = service_.RequestPayout({std::string{request.source_identifier},
                                                    std::string{payout->address}, payout->amount,
                                                    request.received_at});
        if (!result.transaction_id.has_value()) {
            return Error(StatusFor(result.error), ErrorName(result.error));
        }
        return {200U, "application/json", "{\"txid\":\"" + Hex(*result.transaction_id) + "\"}"};
    } catch (const std::bad_alloc&) {
        return Error(503U, "allocation_failure");
    } catch (...) {
        return Error(503U, "internal_error");
    }
}

} // namespace nova::faucet
