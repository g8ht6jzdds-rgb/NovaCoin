#include "explorer/explorer.hpp"
#include "explorer/http_response_parser.hpp"
#include "explorer/snapshot_response_parser.hpp"

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace nova::explorer
{
namespace
{

#ifdef _WIN32
using NativeSocket = SOCKET;
using NativeSocketLength = int;
using NativeSocketIoSize = int;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
void CloseSocket(const NativeSocket socket) noexcept
{
    if (socket != kInvalidSocket) {
        static_cast<void>(closesocket(socket));
    }
}
class WinsockScope final
{
  public:
    [[nodiscard]] bool Start() noexcept
    {
        WSADATA data{};
        started_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
        return started_;
    }
    ~WinsockScope()
    {
        if (started_) {
            WSACleanup();
        }
    }

  private:
    bool started_{};
};
#else
using NativeSocket = int;
using NativeSocketLength = socklen_t;
using NativeSocketIoSize = std::size_t;
constexpr NativeSocket kInvalidSocket = -1;
void CloseSocket(const NativeSocket socket) noexcept
{
    if (socket != kInvalidSocket) {
        static_cast<void>(close(socket));
    }
}
#endif

class Socket final
{
  public:
    explicit Socket(const NativeSocket socket = kInvalidSocket) noexcept : socket_(socket) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket()
    {
        CloseSocket(socket_);
    }
    [[nodiscard]] NativeSocket get() const noexcept
    {
        return socket_;
    }
    [[nodiscard]] bool valid() const noexcept
    {
        return socket_ != kInvalidSocket;
    }

  private:
    NativeSocket socket_;
};

[[nodiscard]] bool IsLoopback(const std::string_view host) noexcept
{
    return host == "127.0.0.1" || host == "::1";
}

[[nodiscard]] bool SetTimeouts(const NativeSocket socket) noexcept
{
#ifdef _WIN32
    constexpr DWORD kTimeoutMilliseconds = 5'000U;
    return setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
                      reinterpret_cast<const char*>(&kTimeoutMilliseconds),
                      sizeof(kTimeoutMilliseconds)) == 0 &&
           setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO,
                      reinterpret_cast<const char*>(&kTimeoutMilliseconds),
                      sizeof(kTimeoutMilliseconds)) == 0;
#else
    constexpr timeval kTimeout{5, 0};
    return setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &kTimeout, sizeof(kTimeout)) == 0 &&
           setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &kTimeout, sizeof(kTimeout)) == 0;
#endif
}

[[nodiscard]] std::string Base64(const std::string_view input)
{
    constexpr std::string_view kAlphabet{
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"};
    std::string result;
    result.reserve(((input.size() + 2U) / 3U) * 4U);
    for (std::size_t offset = 0U; offset < input.size(); offset += 3U) {
        const auto first = static_cast<std::uint8_t>(input[offset]);
        const auto second =
            offset + 1U < input.size() ? static_cast<std::uint8_t>(input[offset + 1U]) : 0U;
        const auto third =
            offset + 2U < input.size() ? static_cast<std::uint8_t>(input[offset + 2U]) : 0U;
        result.push_back(kAlphabet[first >> 2U]);
        result.push_back(kAlphabet[((first & 0x03U) << 4U) | (second >> 4U)]);
        result.push_back(
            offset + 1U < input.size() ? kAlphabet[((second & 0x0FU) << 2U) | (third >> 6U)] : '=');
        result.push_back(offset + 2U < input.size() ? kAlphabet[third & 0x3FU] : '=');
    }
    return result;
}

[[nodiscard]] std::optional<std::string> RequestSnapshot(const RpcSnapshotConfig& config) noexcept
{
#ifdef _WIN32
    WinsockScope winsock;
    if (!winsock.Start()) {
        return std::nullopt;
    }
#endif
    const bool ipv6 = config.host == "::1";
    Socket socket{::socket(ipv6 ? AF_INET6 : AF_INET, SOCK_STREAM, IPPROTO_TCP)};
    if (!socket.valid() || !SetTimeouts(socket.get())) {
        return std::nullopt;
    }
    if (ipv6) {
        sockaddr_in6 endpoint{};
        endpoint.sin6_family = AF_INET6;
        endpoint.sin6_port = htons(config.port);
        if (inet_pton(AF_INET6, "::1", &endpoint.sin6_addr) != 1 ||
            connect(socket.get(), reinterpret_cast<const sockaddr*>(&endpoint),
                    static_cast<NativeSocketLength>(sizeof(endpoint))) != 0) {
            return std::nullopt;
        }
    } else {
        sockaddr_in endpoint{};
        endpoint.sin_family = AF_INET;
        endpoint.sin_port = htons(config.port);
        endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(socket.get(), reinterpret_cast<const sockaddr*>(&endpoint),
                    static_cast<NativeSocketLength>(sizeof(endpoint))) != 0) {
            return std::nullopt;
        }
    }
    constexpr std::string_view kBody{
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"getexplorersnapshot\"}"};
    const auto credentials = Base64(config.username + ":" + config.password);
    const std::string request{
        "POST /rpc HTTP/1.1\r\nHost: " + config.host + "\r\nAuthorization: Basic " + credentials +
        "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(kBody.size()) +
        "\r\nConnection: close\r\n\r\n" + std::string{kBody}};
    std::size_t sent{};
    while (sent < request.size()) {
        const auto result = send(socket.get(), request.data() + sent,
                                 static_cast<NativeSocketIoSize>(request.size() - sent), 0);
        if (result <= 0) {
            return std::nullopt;
        }
        sent += static_cast<std::size_t>(result);
    }
    std::string response;
    response.reserve(std::min(config.max_response_bytes, std::size_t{8U * 1024U}));
    std::array<char, 4096U> buffer{};
    while (true) {
        const auto received =
            recv(socket.get(), buffer.data(), static_cast<NativeSocketIoSize>(buffer.size()), 0);
        if (received == 0) {
            break;
        }
        if (received < 0 || response.size() > config.max_response_bytes ||
            static_cast<std::size_t>(received) > config.max_response_bytes - response.size()) {
            return std::nullopt;
        }
        response.append(buffer.data(), static_cast<std::size_t>(received));
    }
    const auto body = detail::ParseRpcSnapshotHttpResponse(response, config.max_response_bytes);
    if (!body.has_value()) {
        return std::nullopt;
    }
    return std::string{*body};
}

} // namespace

AuthenticatedRpcSnapshotSource::AuthenticatedRpcSnapshotSource(RpcSnapshotConfig config) noexcept
    : config_(std::move(config))
{
}

std::unique_ptr<AuthenticatedRpcSnapshotSource>
AuthenticatedRpcSnapshotSource::Create(RpcSnapshotConfig config) noexcept
{
    if (!IsLoopback(config.host) || config.port == 0U || config.username.empty() ||
        config.password.empty() || config.max_response_bytes == 0U || config.network == nullptr) {
        return nullptr;
    }
    try {
        return std::unique_ptr<AuthenticatedRpcSnapshotSource>{
            new AuthenticatedRpcSnapshotSource{std::move(config)}};
    } catch (...) {
        return nullptr;
    }
}

std::optional<ExplorerSnapshot> AuthenticatedRpcSnapshotSource::ReadSnapshot() const noexcept
{
    const auto response = RequestSnapshot(config_);
    return response.has_value() ? detail::ParseRpcSnapshotBody(
                                      *response, config_.max_response_bytes, *config_.network)
                                : std::nullopt;
}

} // namespace nova::explorer
