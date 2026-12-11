#include <gtest/gtest.h>

#include "faucet/faucet.hpp"
#include "faucet/http.hpp"
#include "faucet/http_server.hpp"
#include "faucet/payout_json_parser.hpp"
#include "faucet/rpc_client.hpp"
#include "faucet/rpc_response_parser.hpp"
#include "wallet/address.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{

#ifdef _WIN32
using TestSocketLength = int;
using TestSocketIoSize = int;
#else
using TestSocketLength = socklen_t;
using TestSocketIoSize = std::size_t;
#endif

std::string SocketRequest(nova::faucet::FaucetLoopbackHttpServer& server,
                          const std::string_view request)
{
#ifdef _WIN32
    const SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket == INVALID_SOCKET) {
        ADD_FAILURE() << "unable to create faucet test socket";
        return {};
    }
#else
    const int socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket < 0) {
        ADD_FAILURE() << "unable to create faucet test socket";
        return {};
    }
#endif
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(server.port());
    endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const auto connected = connect(socket, reinterpret_cast<const sockaddr*>(&endpoint),
                                   static_cast<TestSocketLength>(sizeof(endpoint)));
    const auto sent = connected == 0 ? send(socket, request.data(),
                                            static_cast<TestSocketIoSize>(request.size()), 0)
                                     : -1;
    if (connected != 0 || sent < 0 || static_cast<std::size_t>(sent) != request.size()) {
#ifdef _WIN32
        static_cast<void>(closesocket(socket));
#else
        static_cast<void>(close(socket));
#endif
        ADD_FAILURE() << "unable to submit faucet socket request";
        return {};
    }
    static_cast<void>(server.Pump(100U));
    static_cast<void>(server.Pump(100U));
    std::array<char, 4'096U> response{};
    const auto received =
        recv(socket, response.data(), static_cast<TestSocketIoSize>(response.size()), 0);
#ifdef _WIN32
    static_cast<void>(closesocket(socket));
#else
    static_cast<void>(close(socket));
#endif
    EXPECT_GT(received, 0);
    return received > 0 ? std::string{response.data(), static_cast<std::size_t>(received)}
                        : std::string{};
}

class FaucetServiceTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        audit_ = std::filesystem::temp_directory_path() / "novacoin-faucet-test" / "audit.log";
        std::error_code error;
        std::filesystem::remove_all(audit_.parent_path(), error);
    }

    void TearDown() override
    {
        std::error_code error;
        std::filesystem::remove_all(audit_.parent_path(), error);
    }

    [[nodiscard]] std::unique_ptr<nova::faucet::FaucetService> Create()
    {
        return nova::faucet::FaucetService::Create(
            nova::consensus::TestnetNetworkParams(),
            {10U, 10U, 60U, 1U, 2U, 64U, 60U, 1U, 2U, 60U, 20U}, audit_,
            [](const nova::wallet::Recipient&) -> std::optional<nova::crypto::Hash256> {
                nova::crypto::Hash256::Bytes transaction{};
                transaction.back() = 0x42U;
                return nova::crypto::Hash256{transaction};
            });
    }

    std::filesystem::path audit_;
};

TEST(FaucetPayoutJsonParser, AcceptsCanonicalObjectAndPreservesInputViews)
{
    constexpr std::string_view input{"{\"address\":\"test-address\",\"amount\":17}"};
    const auto parsed = nova::faucet::detail::ParsePayoutJson(input);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->address, "test-address");
    EXPECT_EQ(parsed->amount, 17);
    EXPECT_EQ(parsed->address.data(), input.data() + std::string_view{"{\"address\":\""}.size());
}

TEST(FaucetPayoutJsonParser, RejectsNoncanonicalAndIncompleteObjects)
{
    constexpr std::array malformed{
        std::string_view{"{\"amount\":1,\"address\":\"x\"}"},
        std::string_view{"{\"address\":\"x\",\"amount\":1,\"amount\":2}"},
        std::string_view{"{ \"address\":\"x\",\"amount\":1}"},
        std::string_view{"{\"address\":\"x\\ny\",\"amount\":1}"},
        std::string_view{"{\"address\":\"x\",\"amount\":01}"},
        std::string_view{"{\"address\":\"x\",\"amount\":1.0}"},
        std::string_view{"{\"address\":\"x\x01y\",\"amount\":1}"},
        std::string_view{"{\"address\":\"x\",\"amount\":1}"
                         " trailing"},
        std::string_view{"{\"address\":\"x\",\"amount\":"},
    };
    for (const auto input : malformed) {
        EXPECT_FALSE(nova::faucet::detail::ParsePayoutJson(input).has_value()) << input;
    }
}

TEST(FaucetPayoutJsonParser, EnforcesSignedAmountConversionBoundaries)
{
    static_assert(std::numeric_limits<nova::primitives::Amount>::digits == 63);
    const auto maximum = std::to_string((std::numeric_limits<nova::primitives::Amount>::max)());
    const auto maximum_input = "{\"address\":\"x\",\"amount\":" + maximum + "}";
    const auto parsed_maximum = nova::faucet::detail::ParsePayoutJson(maximum_input);
    ASSERT_TRUE(parsed_maximum.has_value());
    EXPECT_EQ(parsed_maximum->amount, (std::numeric_limits<nova::primitives::Amount>::max)());

    constexpr std::string_view overflow_input{"{\"address\":\"x\",\"amount\":9223372036854775808}"};
    EXPECT_FALSE(nova::faucet::detail::ParsePayoutJson(overflow_input).has_value());
}

TEST_F(FaucetServiceTest, PaysOnlyTestnetAddressAndWritesDurableAuditWithoutSourceIdentity)
{
    auto service = Create();
    ASSERT_NE(service, nullptr);
    nova::crypto::Hash160 key_hash{};
    const auto address =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::TestnetNetworkParams());
    ASSERT_TRUE(address.has_value());
    const auto paid = service->RequestPayout({"requester-opaque-token", *address, 10U, 100U});
    ASSERT_EQ(paid.error, nova::faucet::FaucetError::kNone);
    ASSERT_TRUE(paid.transaction_id.has_value());
    EXPECT_TRUE(std::filesystem::is_regular_file(audit_));
    std::ifstream audit{audit_};
    const std::string audit_text{std::istreambuf_iterator<char>{audit},
                                 std::istreambuf_iterator<char>{}};
    EXPECT_NE(audit_text.find("source_sha256="), std::string::npos);
    EXPECT_EQ(audit_text.find("requester-opaque-token"), std::string::npos);
    const auto wrong_network =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::RegtestNetworkParams());
    ASSERT_TRUE(wrong_network.has_value());
    EXPECT_EQ(service->RequestPayout({"other", *wrong_network, 10U, 100U}).error,
              nova::faucet::FaucetError::kWrongNetworkAddress);
}

TEST_F(FaucetServiceTest, EnforcesRateLimitMaximumPayoutAndKillSwitch)
{
    auto service = Create();
    ASSERT_NE(service, nullptr);
    nova::crypto::Hash160 key_hash{};
    const auto address =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::TestnetNetworkParams());
    ASSERT_TRUE(address.has_value());
    EXPECT_EQ(service->RequestPayout({"same", *address, 11U, 100U}).error,
              nova::faucet::FaucetError::kInvalidRequest);
    EXPECT_EQ(service->RequestPayout({"same", *address, 10U, 100U}).error,
              nova::faucet::FaucetError::kNone);
    EXPECT_EQ(service->RequestPayout({"same", *address, 10U, 101U}).error,
              nova::faucet::FaucetError::kRateLimited);
    service->SetEnabled(false);
    EXPECT_EQ(service->RequestPayout({"new", *address, 10U, 200U}).error,
              nova::faucet::FaucetError::kDisabled);
    EXPECT_FALSE(service->metrics().enabled);
}

TEST_F(FaucetServiceTest, PersistsSourceAddressGlobalQuotaAndKillSwitchAcrossRestart)
{
    nova::crypto::Hash160 key_hash{};
    const auto address =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::TestnetNetworkParams());
    ASSERT_TRUE(address.has_value());
    {
        auto service = Create();
        ASSERT_NE(service, nullptr);
        EXPECT_EQ(service->RequestPayout({"source", *address, 10U, 100U}).error,
                  nova::faucet::FaucetError::kNone);
    }
    {
        auto service = Create();
        ASSERT_NE(service, nullptr);
        EXPECT_EQ(service->RequestPayout({"source", *address, 10U, 101U}).error,
                  nova::faucet::FaucetError::kRateLimited);
        service->SetEnabled(false);
    }
    {
        auto service = Create();
        ASSERT_NE(service, nullptr);
        EXPECT_FALSE(service->metrics().enabled);
        EXPECT_EQ(service->RequestPayout({"different", *address, 10U, 200U}).error,
                  nova::faucet::FaucetError::kDisabled);
    }
}

TEST(FaucetService, RefusesAnyNetworkOtherThanTestnet)
{
    EXPECT_EQ(nova::faucet::FaucetService::Create(
                  nova::consensus::RegtestNetworkParams(),
                  {1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U}, "audit.log",
                  [](const nova::wallet::Recipient&) { return std::nullopt; }),
              nullptr);
}

TEST(FaucetRpcResponseParser, AcceptsTheExistingBoundedCanonicalResponse)
{
    constexpr std::string_view txid{
        "0000000000000000000000000000000000000000000000000000000000000000"};
    const std::string body{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\"" + std::string{txid} +
                           "\"}"};
    const std::string response{"HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) +
                               "\r\n\r\n" + body};
    const auto parsed = nova::faucet::detail::ParsePayoutRpcHttpResponse(response, response.size());
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, nova::crypto::Hash256{});
}

TEST(FaucetRpcResponseParser, RejectsMalformedStatusHeadersLengthAndJsonRpcBody)
{
    constexpr std::string_view txid{
        "0000000000000000000000000000000000000000000000000000000000000000"};
    const std::string valid_body{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\"" + std::string{txid} +
                                 "\"}"};
    const auto make_response = [](const std::string_view status, const std::string_view headers,
                                  const std::string_view body) {
        return std::string{"HTTP/1.1 "} + std::string{status} + "\r\n" + std::string{headers} +
               "\r\n\r\n" + std::string{body};
    };
    const auto body_size = std::to_string(valid_body.size());
    const std::string trailing_json{valid_body + " trailing"};
    const auto overflow_length = std::to_string((std::numeric_limits<std::size_t>::max)()) + "0";
    const std::array malformed{
        make_response("500 Internal Server Error", "Content-Length: " + body_size, valid_body),
        make_response("200 OK", "X-Content-Length: " + body_size, valid_body),
        make_response("200 OK", "Content-Length: " + body_size + "\r\nContent-Length: " + body_size,
                      valid_body),
        make_response("200 OK", "Content-Length: " + overflow_length, valid_body),
        make_response("200 OK", "Content-Length: " + std::to_string(valid_body.size() - 1U),
                      valid_body),
        make_response("200 OK", "Content-Length: " + body_size,
                      "{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":\"" + std::string{txid} + "\"}"),
        make_response("200 OK", "Content-Length: " + body_size,
                      "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\"not-a-hash\"}"),
        make_response("200 OK", "Content-Length: " + std::to_string(trailing_json.size()),
                      trailing_json),
    };
    for (const auto& response : malformed) {
        EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(response, 4'096U).has_value())
            << response;
    }
}

TEST(FaucetRpcResponseParser, RejectsControlBytesInStatusAndHeaderValues)
{
    constexpr std::string_view txid{
        "0000000000000000000000000000000000000000000000000000000000000000"};
    const std::string body{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\"" + std::string{txid} +
                           "\"}"};
    const auto length = std::to_string(body.size());
    for (unsigned int control = 0U; control <= 0x1FU; ++control) {
        if (control == static_cast<unsigned int>('\t')) {
            continue;
        }
        auto response =
            std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} + length + "\r\nX-Extension: value";
        response.push_back(static_cast<char>(control));
        response += "tail\r\n\r\n" + body;
        EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(response, 4'096U).has_value())
            << control;
    }
    const auto del = std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} + length +
                     "\r\nX-Extension: value\x7Ftail\r\n\r\n" + body;
    EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(del, 4'096U).has_value());

    auto malformed_status = std::string{"HTTP/1.1 200 "};
    malformed_status.push_back('\x01');
    malformed_status += "OK\r\nContent-Length: " + length + "\r\n\r\n" + body;
    EXPECT_FALSE(
        nova::faucet::detail::ParsePayoutRpcHttpResponse(malformed_status, 4'096U).has_value());

    const auto horizontal_tab = std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} + length +
                                "\r\nX-Extension: value\tallowed\r\n\r\n" + body;
    EXPECT_TRUE(
        nova::faucet::detail::ParsePayoutRpcHttpResponse(horizontal_tab, 4'096U).has_value());
}

TEST(FaucetRpcResponseParser, RejectsTransferEncodingAlongsideContentLength)
{
    constexpr std::string_view txid{
        "0000000000000000000000000000000000000000000000000000000000000000"};
    const std::string body{"{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\"" + std::string{txid} +
                           "\"}"};
    const auto make_response = [&body](const std::string_view transfer_encoding) {
        return std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} + std::to_string(body.size()) +
               "\r\nTransfer-Encoding: " + std::string{transfer_encoding} + "\r\n\r\n" + body;
    };

    for (const auto& transfer_encoding : {"chunked", "identity"}) {
        const auto response = make_response(transfer_encoding);
        EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(response, 4'096U).has_value())
            << transfer_encoding;
    }

    const auto malformed_name = std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} +
                                std::to_string(body.size()) +
                                "\r\nTransfer-Encoding : chunked\r\n\r\n" + body;
    EXPECT_FALSE(
        nova::faucet::detail::ParsePayoutRpcHttpResponse(malformed_name, 4'096U).has_value());

    const auto folded = std::string{"HTTP/1.1 200 OK\r\nContent-Length: "} +
                        std::to_string(body.size()) + "\r\n Transfer-Encoding: chunked\r\n\r\n" +
                        body;
    EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(folded, 4'096U).has_value());
}

TEST(FaucetRpcResponseParser, EnforcesTheConfiguredWholeResponseSizeBoundary)
{
    constexpr std::string_view body{
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":\""
        "0000000000000000000000000000000000000000000000000000000000000000\"}"};
    const std::string response{"HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) +
                               "\r\n\r\n" + std::string{body}};
    EXPECT_TRUE(
        nova::faucet::detail::ParsePayoutRpcHttpResponse(response, response.size()).has_value());
    EXPECT_FALSE(nova::faucet::detail::ParsePayoutRpcHttpResponse(response, response.size() - 1U)
                     .has_value());
}

TEST(FaucetRpcClient, RefusesNonLoopbackDisabledAndNonTestnetConfigurations)
{
    auto enabled_testnet = nova::consensus::TestnetNetworkParams();
    enabled_testnet.enabled = true;
    auto disabled_testnet = enabled_testnet;
    disabled_testnet.enabled = false;
    ASSERT_EQ(nova::consensus::CheckNetworkParams(enabled_testnet),
              nova::consensus::NetworkParamsError::kNone);
    EXPECT_EQ(nova::faucet::FaucetRpcClient::Create(
                  {"198.51.100.1", 28332U, "faucet", "secret", 1024U, &enabled_testnet}),
              nullptr);
    EXPECT_EQ(nova::faucet::FaucetRpcClient::Create(
                  {"127.0.0.1", 28332U, "faucet", "secret", 1024U, &disabled_testnet}),
              nullptr);
    EXPECT_EQ(nova::faucet::FaucetRpcClient::Create({"127.0.0.1", 28332U, "faucet", "secret", 1024U,
                                                     &nova::consensus::RegtestNetworkParams()}),
              nullptr);
}

TEST(FaucetRpcClient, FailsClosedWhenRestrictedLoopbackRpcIsUnavailable)
{
    auto enabled_testnet = nova::consensus::TestnetNetworkParams();
    enabled_testnet.enabled = true;
    const auto client = nova::faucet::FaucetRpcClient::Create(
        {"127.0.0.1", 1U, "faucet", "secret", 1024U, &enabled_testnet});
    ASSERT_NE(client, nullptr);
    nova::wallet::Recipient recipient{};
    recipient.amount = 10U;
    EXPECT_FALSE(client->Pay(recipient).has_value());
}

TEST_F(FaucetServiceTest, HttpTransportRejectsMalformedAndWrongNetworkRequestsBeforePayout)
{
    auto service = Create();
    ASSERT_NE(service, nullptr);
    const auto transport =
        nova::faucet::FaucetHttpService::Create({"127.0.0.1", {256U, 64U}}, *service);
    ASSERT_NE(transport, nullptr);
    const auto wrong_method = transport->Handle({"GET", "/api/v1/request", "", "127.0.0.1", 100U});
    EXPECT_EQ(wrong_method.status, 405U);
    const auto malformed = transport->Handle(
        {"POST", "/api/v1/request", "{\"amount\":10,\"address\":\"x\"}", "127.0.0.1", 100U});
    EXPECT_EQ(malformed.status, 400U);
    nova::crypto::Hash160 key_hash{};
    const auto regtest =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::RegtestNetworkParams());
    ASSERT_TRUE(regtest.has_value());
    const auto wrong_network =
        transport->Handle({"POST", "/api/v1/request",
                           "{\"address\":\"" + *regtest + "\",\"amount\":10}", "127.0.0.1", 100U});
    EXPECT_EQ(wrong_network.status, 400U);
    EXPECT_NE(wrong_network.body.find("wrong_network_address"), std::string::npos)
        << wrong_network.body;
}

TEST_F(FaucetServiceTest, SocketTransportIsLoopbackOnlyBoundedAndUsesPeerIdentity)
{
    auto service = Create();
    ASSERT_NE(service, nullptr);
    const auto transport =
        nova::faucet::FaucetHttpService::Create({"127.0.0.1", {256U, 64U}}, *service);
    ASSERT_NE(transport, nullptr);
    EXPECT_EQ(nova::faucet::FaucetLoopbackHttpServer::Create(
                  {"0.0.0.0", 0U, 2U, 256U, 256U, 1'024U, 30U}, *transport),
              nullptr);
    EXPECT_EQ(nova::faucet::FaucetLoopbackHttpServer::Create(
                  {"127.0.0.1", 0U, 2U, (std::numeric_limits<std::size_t>::max)(), 1U, 1'024U, 30U},
                  *transport),
              nullptr);
    const auto server = nova::faucet::FaucetLoopbackHttpServer::Create(
        {"127.0.0.1", 0U, 2U, 256U, 256U, 1'024U, 30U}, *transport);
    ASSERT_NE(server, nullptr);
    nova::crypto::Hash160 key_hash{};
    const auto address =
        nova::wallet::EncodeP2pkhAddress(key_hash, nova::consensus::TestnetNetworkParams());
    ASSERT_TRUE(address.has_value());
    const std::string body{"{\"address\":\"" + *address + "\",\"amount\":10}"};
    const std::string request{
        "POST /api/v1/request HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body};
    const auto paid = SocketRequest(*server, request);
    EXPECT_TRUE(paid.starts_with("HTTP/1.1 200")) << paid;
    EXPECT_NE(paid.find("\"txid\""), std::string::npos);
    const auto repeat = SocketRequest(*server, request);
    EXPECT_TRUE(repeat.starts_with("HTTP/1.1 429")) << repeat;
    const auto malformed = SocketRequest(
        *server, "POST /api/v1/request HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 0\r\n\r\n");
    EXPECT_TRUE(malformed.starts_with("HTTP/1.1 400"));
}

} // namespace
