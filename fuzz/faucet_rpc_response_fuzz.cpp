#include "faucet/rpc_response_parser.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size)
{
    constexpr std::size_t kMaximumFuzzInputBytes = 4'096U;
    if (size > kMaximumFuzzInputBytes) {
        return 0;
    }
    const char* bytes = size == 0U ? "" : reinterpret_cast<const char*>(data);
    const auto response = std::string_view{bytes, size};
    static_cast<void>(
        nova::faucet::detail::ParsePayoutRpcHttpResponse(response, kMaximumFuzzInputBytes));
    return 0;
}
