#include "rpc/http_limits.hpp"
#include "rpc/http_request_parser.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string_view>

namespace
{

constexpr std::size_t kMaxHeaderBytes = nova::rpc::kNodeRpcHttpHeaderBytes;
constexpr std::size_t kMaxBodyBytes = nova::rpc::kNodeRpcHttpBodyBytes;
constexpr std::size_t kMaxInputBytes = kMaxHeaderBytes + kMaxBodyBytes;

[[nodiscard]] bool IsViewInsideInput(const std::string_view input,
                                     const std::string_view view) noexcept
{
    if (view.data() == nullptr) {
        return view.empty();
    }
    if (input.data() == nullptr) {
        return false;
    }

    constexpr auto kMaxAddress =
        static_cast<std::uintmax_t>(std::numeric_limits<std::uintptr_t>::max());
    const auto input_begin =
        static_cast<std::uintmax_t>(reinterpret_cast<std::uintptr_t>(input.data()));
    const auto view_begin =
        static_cast<std::uintmax_t>(reinterpret_cast<std::uintptr_t>(view.data()));
    const auto input_size = static_cast<std::uintmax_t>(input.size());
    const auto view_size = static_cast<std::uintmax_t>(view.size());
    if (input_size > kMaxAddress - input_begin || view_size > kMaxAddress - view_begin) {
        return false;
    }

    const auto input_end = input_begin + input_size;
    const auto view_end = view_begin + view_size;
    return view_begin >= input_begin && view_end <= input_end;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size)
{
    if (size > kMaxInputBytes) {
        return 0;
    }

    const std::string_view input =
        size == 0U ? std::string_view{}
                   : std::string_view{reinterpret_cast<const char*>(data), size};
    constexpr std::string_view kSentinel{"fuzz-sentinel"};
    nova::rpc::detail::ParsedHttpRequest result{kSentinel, kSentinel, kSentinel};
    const auto state =
        nova::rpc::detail::ParseHttpRequest(input, kMaxHeaderBytes, kMaxBodyBytes, result);

    if (state == nova::rpc::detail::HttpParseState::kReady) {
        if (result.method != "POST" || result.body.size() > kMaxBodyBytes ||
            result.authorization.size() > kMaxHeaderBytes ||
            !IsViewInsideInput(input, result.method) ||
            !IsViewInsideInput(input, result.authorization) ||
            !IsViewInsideInput(input, result.body)) {
            std::abort();
        }
    } else if (result.method != kSentinel || result.authorization != kSentinel ||
               result.body != kSentinel) {
        std::abort();
    }
    return 0;
}
