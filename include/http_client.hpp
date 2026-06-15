#pragma once
#include <string>
#include <map>
#include <optional>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>

// namespace alias, done by the compiler before producing the linker.
namespace beast = boost::beast;
namespace http = boost::beast::http;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;

/**
 * @brief HTTPS client for Polymarket API with sync and async support
 *
 * Uses Boost.Beast for HTTPS requests with SSL/TLS.
 * Supports both synchronous and asynchronous operations.
 */
class HttpClient {
private:
    std::string host_;
    std::string port_;

    // Asio components
    net::io_context* ioc_ptr_;  // Pointer to io_context (may be owned or referenced)
    bool owns_ioc_;             // Whether we own the io_context
    ssl::context ssl_ctx_;
    std::optional<tcp::resolver> resolver_;
    std::optional<beast::ssl_stream<beast::tcp_stream>> stream_;

public:
    /**
     * @brief Constructor (synchronous mode - owns io_context)
     * @param host Hostname (e.g., "clob.polymarket.com")
     * @param port Port (default "443" for HTTPS)
     */
    HttpClient(const std::string& host, const std::string& port = "443");

    /**
     * @brief Constructor (async mode - shared io_context)
     * @param ioc Shared io_context for async operations
     * @param host Hostname (e.g., "clob.polymarket.com")
     * @param port Port (default "443" for HTTPS)
     */
    HttpClient(net::io_context& ioc, const std::string& host, const std::string& port = "443");

    /**
     * @brief Make a GET request
     * @param target Path (e.g., "/markets")
     * @return Response body as string
     * @throws std::runtime_error on failure
     */
    std::string get(const std::string& target);

    /**
     * @brief Make a POST request with custom headers (synchronous)
     * @param target Path (e.g., "/auth/api-key")
     * @param body Request body (JSON string)
     * @param headers Custom headers (e.g., {"POLY_ADDRESS": "0x...", "POLY_SIGNATURE": "0x..."})
     * @return Response body as string
     * @throws std::runtime_error on failure
     */
    std::string post(
        const std::string& target,
        const std::string& body,
        const std::map<std::string, std::string>& headers = {}
    );

    /**
     * @brief Make an async POST request with custom headers
     * @param target Path (e.g., "/order")
     * @param body Request body (JSON string)
     * @param headers Custom headers
     * @param handler Callback function(boost::system::error_code, std::string response_body)
     *
     * The handler will be invoked when the request completes or fails.
     * On success, ec will be empty and response_body will contain the response.
     * On error, ec will contain the error and response_body will be empty.
     */
    void async_post(
        const std::string& target,
        const std::string& body,
        const std::map<std::string, std::string>& headers,
        std::function<void(boost::system::error_code, std::string)> handler
    );

    /**
     * @brief Make an async DELETE request with custom headers
     * @param target Path (e.g., "/order?orderID=123")
     * @param headers Custom headers
     * @param handler Callback function(boost::system::error_code, std::string response_body)
     *
     * The handler will be invoked when the request completes or fails.
     * On success, ec will be empty and response_body will contain the response.
     * On error, ec will contain the error and response_body will be empty.
     */
    void async_delete(
        const std::string& target,
        const std::map<std::string, std::string>& headers,
        std::function<void(boost::system::error_code, std::string)> handler
    );

    /**
     * @brief Close connection
     */
    ~HttpClient();
};
