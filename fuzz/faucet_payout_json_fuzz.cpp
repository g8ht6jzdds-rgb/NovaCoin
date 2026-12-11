#include "faucet/payout_json_parser.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size)
{
    const char* bytes = size == 0U ? "" : reinterpret_cast<const char*>(data);
    const auto input = std::string_view{bytes, size};
    const auto parsed = nova::faucet::detail::ParsePayoutJson(input);
    if (parsed.has_value()) {
        const auto input_begin = reinterpret_cast<std::uintptr_t>(input.data());
        const auto address_begin = reinterpret_cast<std::uintptr_t>(parsed->address.data());
        if (address_begin < input_begin) {
            std::abort();
        }
        const auto offset = address_begin - input_begin;
        if (offset > input.size() || parsed->address.size() > input.size() - offset) {
            std::abort();
        }
        static_cast<void>(parsed->amount);
    }
    return 0;
}
