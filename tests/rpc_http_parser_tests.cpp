#include "rpc/http_limits.hpp"
#include "rpc/http_request_parser.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <string_view>

namespace nova::rpc::detail
{
namespace
{

constexpr std::size_t kHeaderLimit = 128U;
constexpr std::size_t kBodyLimit = 16U;

[[nodiscard]] std::string Request(const std::string_view headers, const std::string_view body)
{
    return "POST /rpc HTTP/1.1\r\n" + std::string{headers} + "\r\n\r\n" + std::string{body};
}

TEST(RpcHttpParser, MatchesHeaderNamesWithoutCaseSensitivity)
{
    const std::string input =
        Request("aUtHoRiZaTiOn: Basic dXNlcjpwYXNz\r\ncOnTeNt-LeNgTh: 1", "x");
    ParsedHttpRequest parsed{};

    EXPECT_EQ(ParseHttpRequest(input, kHeaderLimit, kBodyLimit, parsed), HttpParseState::kReady);
    EXPECT_EQ(parsed.authorization, "Basic dXNlcjpwYXNz");
    EXPECT_EQ(parsed.body, "x");
}

TEST(RpcHttpParser, TrimsOnlySpaceAndHorizontalTabAroundFieldValues)
{
    const auto input = Request("Content-Length:\t1 \t", "x");
    ParsedHttpRequest parsed{};

    EXPECT_EQ(ParseHttpRequest(input, kHeaderLimit, kBodyLimit, parsed), HttpParseState::kReady);
    EXPECT_EQ(parsed.body, "x");
}

TEST(RpcHttpParser, AcceptsExactBodyBoundaryAndBindsParsedViews)
{
    const std::string input =
        Request("Authorization: Basic dXNlcjpwYXNz\r\nContent-Length: 16", "0123456789abcdef");
    ParsedHttpRequest parsed{};

    EXPECT_EQ(ParseHttpRequest(input, kHeaderLimit, kBodyLimit, parsed), HttpParseState::kReady);
    EXPECT_EQ(parsed.method, "POST");
    EXPECT_EQ(parsed.authorization, "Basic dXNlcjpwYXNz");
    EXPECT_EQ(parsed.body, "0123456789abcdef");
    EXPECT_EQ(parsed.method.data(), input.data() + input.find("POST"));
    EXPECT_EQ(parsed.authorization.data(), input.data() + input.find("Basic dXNlcjpwYXNz"));
    EXPECT_EQ(parsed.body.data(), input.data() + input.find("\r\n\r\n") + 4U);
}

TEST(RpcHttpParser, DistinguishesIncompleteHeaderAndBodyAtTheirLimits)
{
    const std::string incomplete_header = "POST /rpc HTTP/1.1\r\nHost: local\r\n";
    ParsedHttpRequest parsed{};
    EXPECT_EQ(ParseHttpRequest(incomplete_header, incomplete_header.size(), kBodyLimit, parsed),
              HttpParseState::kIncomplete);
    EXPECT_EQ(
        ParseHttpRequest(incomplete_header + "X", incomplete_header.size(), kBodyLimit, parsed),
        HttpParseState::kInvalid);

    const auto complete_header = Request("Content-Length: 4", "");
    EXPECT_EQ(ParseHttpRequest(complete_header, complete_header.size(), kBodyLimit, parsed),
              HttpParseState::kIncomplete);
}

TEST(RpcHttpParser, KeepsUnterminatedLfInputIncompleteUntilHeaderLimit)
{
    const std::string input = "POST /rpc HTTP/1.1\nContent-Length: 0\n\n";
    ParsedHttpRequest parsed{"sentinel-method", "sentinel-auth", "sentinel-body"};

    EXPECT_EQ(ParseHttpRequest(input, input.size(), kBodyLimit, parsed),
              HttpParseState::kIncomplete);
    EXPECT_EQ(parsed.method, "sentinel-method");
    EXPECT_EQ(ParseHttpRequest(input, input.size() - 1U, kBodyLimit, parsed),
              HttpParseState::kInvalid);
    EXPECT_EQ(parsed.method, "sentinel-method");
}

TEST(RpcHttpParser, RejectsMalformedFramingAndOverflowWithoutPublishingPartialResult)
{
    const ParsedHttpRequest sentinel{"sentinel-method", "sentinel-auth", "sentinel-body"};
    const std::string too_large_length = Request(
        "Content-Length: " + std::to_string(std::numeric_limits<std::size_t>::max()) + "0", "");
    const auto del_value =
        Request(std::string{"Content-Length:"} + static_cast<char>(0x7FU) + "1", "x");
    auto nul_value = Request("X: value\r\nContent-Length: 0", "");
    const auto nul_start = nul_value.find("value");
    ASSERT_NE(nul_start, std::string::npos);
    nul_value.insert(nul_start + 5U, 1U, '\0');
    const std::string cases[] = {
        Request("", "body"),
        Request("Content-Length: 1\r\nContent-Length: 1", "x"),
        Request("Content-Length: 1\r\ncontent-length: 1", "x"),
        Request("Authorization: Basic a\r\nauthorization: Basic b\r\nContent-Length: 1", "x"),
        Request("tRaNsFeR-EnCoDiNg: chunked", "0\r\n\r\n"),
        Request("Content-Length: 1\r\nTransfer-Encoding: chunked", "x"),
        Request("Content-Length: 1\r\nTransfer-Encoding : chunked", "x"),
        Request("Content-Length:\v1", "x"),
        Request("Content-Length:\f1", "x"),
        Request("X: invalid\rlone\r\nContent-Length: 0", ""),
        del_value,
        nul_value,
        Request("Content-Length: 1\r\n Transfer-Encoding: chunked", "x"),
        Request("Content-Length: +1", "x"),
        Request("Content-Length: 17", ""),
        too_large_length,
        Request("Content-Length: 1", "xy"),
        "GET /rpc HTTP/1.1\r\nContent-Length: 0\r\n\r\n",
    };

    for (const auto& input : cases) {
        SCOPED_TRACE(input);
        ParsedHttpRequest parsed = sentinel;
        EXPECT_EQ(ParseHttpRequest(input, kHeaderLimit, kBodyLimit, parsed),
                  HttpParseState::kInvalid);
        EXPECT_EQ(parsed.method, sentinel.method);
        EXPECT_EQ(parsed.authorization, sentinel.authorization);
        EXPECT_EQ(parsed.body, sentinel.body);
    }
}

TEST(RpcHttpParser, RejectsHeaderOneByteOverLimitAndKeepsIncompleteBodyUnpublished)
{
    ParsedHttpRequest parsed{"sentinel-method", "sentinel-auth", "sentinel-body"};
    const auto valid = Request("Content-Length: 1", "x");
    const auto header_end = valid.find("\r\n\r\n") + 4U;
    ASSERT_GT(header_end, 0U);
    EXPECT_EQ(ParseHttpRequest(valid, header_end - 1U, kBodyLimit, parsed),
              HttpParseState::kInvalid);
    EXPECT_EQ(parsed.method, "sentinel-method");

    const auto incomplete_body = Request("Content-Length: 2", "x");
    EXPECT_EQ(ParseHttpRequest(incomplete_body, kHeaderLimit, kBodyLimit, parsed),
              HttpParseState::kIncomplete);
    EXPECT_EQ(parsed.method, "sentinel-method");
}

TEST(RpcHttpParser, AcceptsHeaderAtExactConfiguredBoundary)
{
    const auto input = Request("Content-Length: 0", "");
    ParsedHttpRequest parsed{};
    const auto header_bytes = input.size();
    EXPECT_EQ(ParseHttpRequest(input, header_bytes, kBodyLimit, parsed), HttpParseState::kReady);
    EXPECT_TRUE(parsed.body.empty());
}

TEST(RpcHttpParser, EnforcesNodeConfiguredHeaderBoundary)
{
    const std::string prefix = "POST /rpc HTTP/1.1\r\nX: ";
    const std::string suffix = "\r\nContent-Length: 0\r\n\r\n";
    ASSERT_LT(prefix.size() + suffix.size(), nova::rpc::kNodeRpcHttpHeaderBytes);
    const std::string value(nova::rpc::kNodeRpcHttpHeaderBytes - prefix.size() - suffix.size(),
                            'a');
    const auto at_limit = prefix + value + suffix;
    ASSERT_EQ(at_limit.size(), nova::rpc::kNodeRpcHttpHeaderBytes);

    ParsedHttpRequest parsed{};
    EXPECT_EQ(ParseHttpRequest(at_limit, nova::rpc::kNodeRpcHttpHeaderBytes,
                               nova::rpc::kNodeRpcHttpBodyBytes, parsed),
              HttpParseState::kReady);

    const auto over_limit = prefix + value + "a" + suffix;
    EXPECT_EQ(ParseHttpRequest(over_limit, nova::rpc::kNodeRpcHttpHeaderBytes,
                               nova::rpc::kNodeRpcHttpBodyBytes, parsed),
              HttpParseState::kInvalid);
}

TEST(RpcHttpParser, EnforcesNodeConfiguredBodyBoundary)
{
    const std::string at_limit_body(nova::rpc::kNodeRpcHttpBodyBytes, 'b');
    const auto at_limit =
        Request("Content-Length: " + std::to_string(at_limit_body.size()), at_limit_body);
    ParsedHttpRequest parsed{};
    ASSERT_EQ(ParseHttpRequest(at_limit, nova::rpc::kNodeRpcHttpHeaderBytes,
                               nova::rpc::kNodeRpcHttpBodyBytes, parsed),
              HttpParseState::kReady);
    EXPECT_EQ(parsed.body.size(), nova::rpc::kNodeRpcHttpBodyBytes);

    const std::string over_limit_body(nova::rpc::kNodeRpcHttpBodyBytes + 1U, 'b');
    const auto over_limit =
        Request("Content-Length: " + std::to_string(over_limit_body.size()), over_limit_body);
    EXPECT_EQ(ParseHttpRequest(over_limit, nova::rpc::kNodeRpcHttpHeaderBytes,
                               nova::rpc::kNodeRpcHttpBodyBytes, parsed),
              HttpParseState::kInvalid);
    EXPECT_EQ(parsed.body.size(), nova::rpc::kNodeRpcHttpBodyBytes);
}

} // namespace
} // namespace nova::rpc::detail
