#include "http_client.hpp"
#include <stdexcept>

HttpClient::HttpClient(const std::string& host, const std::string& port)
    : host_(host), port_(port),
      ioc_ptr_(new net::io_context()),
      owns_ioc_(true),
      ssl_ctx_(ssl::context::tlsv12_client) {
    // Construct resolver and stream after io_context
    resolver_.emplace(*ioc_ptr_);
    stream_.emplace(*ioc_ptr_, ssl_ctx_);

    // Set SNI hostname for SSL verification
    if (!SSL_set_tlsext_host_name(stream_->native_handle(), host_.c_str())) {
        beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        throw beast::system_error{ec};
    }
}

HttpClient::HttpClient(net::io_context& ioc, const std::string& host, const std::string& port)
    : host_(host), port_(port),
      ioc_ptr_(&ioc),
      owns_ioc_(false),
      ssl_ctx_(ssl::context::tlsv12_client) {
    // Construct resolver and stream
    resolver_.emplace(ioc);
    stream_.emplace(ioc, ssl_ctx_);

    // Set SNI hostname for SSL verification
    if (!SSL_set_tlsext_host_name(stream_->native_handle(), host_.c_str())) {
        beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        throw beast::system_error{ec};
    }
}

std::string HttpClient::get(const std::string& target) {
    try {
        // resolve hostname to ip address
        auto const results = resolver_->resolve(host_, port_);

        // connect to server
        beast::get_lowest_layer(*stream_).connect(results);

        // perform SSL handshake
        stream_->handshake(ssl::stream_base::client);

        // create http get request
        http::request<http::string_body> req{http::verb::get, target, 11};
        req.set(http::field::host, host_);
        req.set(http::field::user_agent, "PolymarketBot/1.0");

        // Send request
        http::write(*stream_, req);

        // Receive response
        beast::flat_buffer buffer;
        http::response<http::string_body> res;
        http::read(*stream_, buffer, res);

        // Check status code
        if (res.result() != http::status::ok) {
            throw std::runtime_error( "HTTP request failed: " +
                std::to_string(res.result_int()) + " " +
                std::string(res.reason()));
        }

        return res.body();

    } catch (const std::exception& e) {
        throw std::runtime_error("HTTP GET failed: " + std::string(e.what()));
    }
}

std::string HttpClient::post(
    const std::string& target,
    const std::string& body,
    const std::map<std::string, std::string>& headers
) {
    try {
        // Resolve hostname to IP address
        auto const results = resolver_->resolve(host_, port_);

        // Connect to server
        beast::get_lowest_layer(*stream_).connect(results);

        // Perform SSL handshake
        stream_->handshake(ssl::stream_base::client);

        // Create HTTP POST request
        http::request<http::string_body> req{http::verb::post, target, 11};
        req.set(http::field::host, host_);
        req.set(http::field::user_agent, "py_clob_client");  // Match Python client
        req.set(http::field::accept, "*/*");
        req.set(http::field::content_type, "application/json");

        // Add custom headers
        for (const auto& [key, value] : headers) {
            req.set(key, value);
        }

        // Set body
        req.body() = body;
        req.prepare_payload();  // Sets Content-Length header

        // Send request
        http::write(*stream_, req);

        // Receive response
        beast::flat_buffer buffer;
        http::response<http::string_body> res;
        http::read(*stream_, buffer, res);

        // Check status code (accept 200 OK or 201 Created)
        if (res.result() != http::status::ok && res.result() != http::status::created) {
            throw std::runtime_error("HTTP request failed: " +
                std::to_string(res.result_int()) + " " +
                std::string(res.reason()) + "\nBody: " + res.body());
        }

        return res.body();

    } catch (const std::exception& e) {
        throw std::runtime_error("HTTP POST failed: " + std::string(e.what()));
    }
}

void HttpClient::async_post(
    const std::string& target,
    const std::string& body,
    const std::map<std::string, std::string>& headers,
    std::function<void(boost::system::error_code, std::string)> handler
) {
    // Recreate stream for fresh connection (avoids SSL stream reuse errors)
    stream_.emplace(*ioc_ptr_, ssl_ctx_);

    // Set SNI hostname for SSL verification
    if (!SSL_set_tlsext_host_name(stream_->native_handle(), host_.c_str())) {
        beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        handler(ec, "");
        return;
    }

    // Step 1: Resolve DNS
    resolver_->async_resolve(
        host_,
        port_,
        [this, target, body, headers, handler](
            beast::error_code ec,
            tcp::resolver::results_type results
        ) {
            if (ec) {
                handler(ec, "");
                return;
            }

            // Step 2: TCP Connect
            beast::get_lowest_layer(*stream_).expires_after(std::chrono::seconds(30));
            beast::get_lowest_layer(*stream_).async_connect(
                results,
                [this, target, body, headers, handler](
                    beast::error_code ec,
                    tcp::resolver::results_type::endpoint_type
                ) {
                    if (ec) {
                        handler(ec, "");
                        return;
                    }

                    // Step 3: SSL Handshake
                    stream_->async_handshake(
                        ssl::stream_base::client,
                        [this, target, body, headers, handler](beast::error_code ec) {
                            if (ec) {
                                handler(ec, "");
                                return;
                            }

                            // Create HTTP POST request
                            auto req = std::make_shared<http::request<http::string_body>>(
                                http::verb::post, target, 11
                            );
                            req->set(http::field::host, host_);
                            req->set(http::field::user_agent, "PolymarketBot/1.0");
                            req->set(http::field::content_type, "application/json");

                            // Add custom headers
                            for (const auto& [key, value] : headers) {
                                req->set(key, value);
                            }

                            // Set body
                            req->body() = body;
                            req->prepare_payload();

                            // Step 4: HTTP Write
                            http::async_write(
                                *stream_,
                                *req,
                                [this, req, handler](beast::error_code ec, std::size_t) {
                                    if (ec) {
                                        handler(ec, "");
                                        return;
                                    }

                                    // Step 5: HTTP Read
                                    auto buffer = std::make_shared<beast::flat_buffer>();
                                    auto res = std::make_shared<http::response<http::string_body>>();

                                    http::async_read(
                                        *stream_,
                                        *buffer,
                                        *res,
                                        [buffer, res, handler](
                                            beast::error_code ec,
                                            std::size_t
                                        ) {
                                            if (ec) {
                                                handler(ec, "");
                                                return;
                                            }

                                            // Check status code
                                            if (res->result() != http::status::ok &&
                                                res->result() != http::status::created) {
                                                // For non-success status, pass response in body
                                                // The handler will check for errors in the JSON
                                                handler(beast::error_code{}, res->body());
                                                return;
                                            }

                                            // Success
                                            handler(beast::error_code{}, res->body());
                                        }
                                    );
                                }
                            );
                        }
                    );
                }
            );
        }
    );
}

void HttpClient::async_delete(
    const std::string& target,
    const std::map<std::string, std::string>& headers,
    std::function<void(boost::system::error_code, std::string)> handler
) {
    // Recreate stream for fresh connection (avoids SSL stream reuse errors)
    stream_.emplace(*ioc_ptr_, ssl_ctx_);

    // Set SNI hostname for SSL verification
    if (!SSL_set_tlsext_host_name(stream_->native_handle(), host_.c_str())) {
        beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        handler(ec, "");
        return;
    }

    // Step 1: Resolve DNS
    resolver_->async_resolve(
        host_,
        port_,
        [this, target, headers, handler](
            beast::error_code ec,
            tcp::resolver::results_type results
        ) {
            if (ec) {
                handler(ec, "");
                return;
            }

            // Step 2: TCP Connect
            beast::get_lowest_layer(*stream_).expires_after(std::chrono::seconds(30));
            beast::get_lowest_layer(*stream_).async_connect(
                results,
                [this, target, headers, handler](
                    beast::error_code ec,
                    tcp::resolver::results_type::endpoint_type
                ) {
                    if (ec) {
                        handler(ec, "");
                        return;
                    }

                    // Step 3: SSL Handshake
                    stream_->async_handshake(
                        ssl::stream_base::client,
                        [this, target, headers, handler](beast::error_code ec) {
                            if (ec) {
                                handler(ec, "");
                                return;
                            }

                            // Create HTTP DELETE request
                            auto req = std::make_shared<http::request<http::string_body>>(
                                http::verb::delete_, target, 11
                            );
                            req->set(http::field::host, host_);
                            req->set(http::field::user_agent, "PolymarketBot/1.0");

                            // Add custom headers
                            for (const auto& [key, value] : headers) {
                                req->set(key, value);
                            }

                            // DELETE requests typically don't have a body
                            req->prepare_payload();

                            // Step 4: HTTP Write
                            http::async_write(
                                *stream_,
                                *req,
                                [this, req, handler](beast::error_code ec, std::size_t) {
                                    if (ec) {
                                        handler(ec, "");
                                        return;
                                    }

                                    // Step 5: HTTP Read
                                    auto buffer = std::make_shared<beast::flat_buffer>();
                                    auto res = std::make_shared<http::response<http::string_body>>();

                                    http::async_read(
                                        *stream_,
                                        *buffer,
                                        *res,
                                        [buffer, res, handler](
                                            beast::error_code ec,
                                            std::size_t
                                        ) {
                                            if (ec) {
                                                handler(ec, "");
                                                return;
                                            }

                                            // Check status code
                                            if (res->result() != http::status::ok) {
                                                // For non-success status, pass response in body
                                                // The handler will check for errors in the JSON
                                                handler(beast::error_code{}, res->body());
                                                return;
                                            }

                                            // Success
                                            handler(beast::error_code{}, res->body());
                                        }
                                    );
                                }
                            );
                        }
                    );
                }
            );
        }
    );
}

HttpClient::~HttpClient() {
    beast::error_code ec;

    // Shutdown SSL gracefully
    if (stream_) {
        stream_->shutdown(ec);
    }

    // Cancel resolver operations
    if (resolver_) {
        resolver_->cancel();
    }

    // Explicitly destroy stream and resolver BEFORE deleting io_context
    stream_.reset();
    resolver_.reset();

    // Now safe to delete the owned io_context
    if (owns_ioc_ && ioc_ptr_) {
        delete ioc_ptr_;
    }
}