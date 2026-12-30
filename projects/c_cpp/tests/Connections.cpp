/*
 * Copyright (c) 2026 Lily (liwybloc)
 *
 * Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
 * or inclusion in a paid product or service is prohibited without prior
 * written permission from the copyright holder.
 *
 * See the LICENSE file in the project root for the full license terms.
 *
 * License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026
 */

#include "Test.hpp"

#include <charconv>
#include <chrono>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string_view>

#include "detail/backend.h"
#include "sonic_ws.hpp"

namespace tests {
    namespace {

        using namespace sonic_ws;
        using namespace sonic_ws::packets;
        using namespace std::chrono_literals;

        constexpr auto host = "127.0.0.1";
        constexpr std::uint32_t wait_ms = 2000;

        class CapturedLog {
            std::ostringstream _output;
            std::streambuf* _previous = std::clog.rdbuf(_output.rdbuf());

        public:
            CapturedLog() = default;
            CapturedLog(const CapturedLog&) = delete;
            CapturedLog& operator=(const CapturedLog&) = delete;
            ~CapturedLog() { std::clog.rdbuf(_previous); }

            [[nodiscard]] std::string str() const { return _output.str(); }
        };

        int availablePort() {
            constexpr std::string_view address = "127.0.0.1:0";
            constexpr swb_options_t options = SWB_OPTIONS_DEFAULT;
            swb_listener_t* raw_listener = nullptr;
            require(swb_listen(reinterpret_cast<const std::uint8_t*>(address.data()),
                address.size(), &options, &raw_listener) == SWB_OK, "Could not reserve a loopback port");
            const std::unique_ptr<swb_listener_t, decltype(&swb_listener_free)> listener(raw_listener, swb_listener_free);

            swb_buffer_t* raw_address = nullptr;
            require(swb_listener_address(listener.get(), &raw_address) == SWB_OK, "Could not query loopback address");
            const std::unique_ptr<swb_buffer_t, decltype(&swb_buffer_free)> bound(raw_address, swb_buffer_free);
            const std::uint8_t* data;
            std::size_t size;
            require(swb_buffer_view(bound.get(), &data, &size) == SWB_OK, "Could not read loopback address");
            const std::string_view bound_address(reinterpret_cast<const char*>(data), size);
            const auto text = bound_address.substr(bound_address.rfind(':') + 1);
            int port = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);
            require(error == std::errc{} && end == text.data() + text.size() && port > 0,
                "Expected a valid assigned loopback port");
            return port;
        }

        ServerSettings serverSettings(int port, const PacketCollection& client_packets = {},
                                      const PacketCollection& server_packets = {}) {
            return {{"host", host}, {"port", port},
                    {"client_packets", client_packets}, {"server_packets", server_packets}};
        }

        ClientSettings clientSettings(int port, const PacketCollection& client_packets = {},
                                      const PacketCollection& server_packets = {}) {
            return {{"host", host}, {"port", port},
                    {"client_packets", client_packets}, {"server_packets", server_packets}};
        }

        void closeNormally(Client& client) {
            auto& connection = client.connection();
            require(connection.close(1000, "done"), "Could not queue normal close");

            const auto deadline = std::chrono::steady_clock::now() + 2s;
            while (!connection.isClosed() && std::chrono::steady_clock::now() < deadline) {
                const auto event = connection.poll(20);
                if (event && event->kind == Connection::EventKind::Close) {
                    require(event->code == 1000, "Unexpected close code");
                    require(event->data == PacketBytes{'d', 'o', 'n', 'e'}, "Unexpected close reason");
                    require(!client.isConnected(), "Client stayed connected after close event");
                    return;
                }
            }
            throw std::runtime_error("Expected a normal close event");
        }

        void lifecycle() {
            requireThrows<std::invalid_argument>([] { Client({{"port", 65536}}); }, "Invalid client port was accepted");
            requireThrows<std::invalid_argument>([] { Client({{"host", "127.0.0.256"}}); }, "Invalid IPv4 host was accepted");
            requireThrows<std::invalid_argument>([] { Server({{"port", 3030}}); }, "Missing server schemas were accepted");

            const int port = availablePort();
            Server server(serverSettings(port));
            Server competing(serverSettings(port));
            Client client(clientSettings(port));
            require(server.port() == port && server.host() == utils::IPv4{127, 0, 0, 1},
                "Server settings were not retained");
            require(client.port() == port && client.host() == utils::IPv4{127, 0, 0, 1},
                "Client settings were not retained");
            require(!server.isListening() && !client.isConnected(), "New endpoints started open");
            requireThrows<std::runtime_error>([&] { client.connect(); }, "Client connected without a listener");
            require(!client.isConnected(), "Failed connect changed client state");

            server.close();
            server.listen();
            server.listen();
            require(server.isListening(), "Listener did not start");
            requireThrows<std::runtime_error>([&] { competing.listen(); }, "Port could be bound twice");
            require(!competing.isListening(), "Failed bind changed server state");
            requireThrows<std::logic_error>([&] { server.on_connect({}); }, "Connect handler changed while listening");

            auto& connection = client.connect();
            require(client.isConnected() && &client.connect() == &connection, "Repeated connect replaced an open connection");
            require(connection.raw_send(PacketBytes{0, 128, 255}), "Could not send a raw binary frame");
            require(!connection.poll(), "Unexpected event from raw connection");
            requireThrows<std::runtime_error>([&] { (void)connection.close(1005); }, "Invalid close code was accepted");
            closeNormally(client);
            require(!connection.raw_send(PacketBytes{1}), "Closed connection accepted a send");

            require(&client.connect() == &connection && client.isConnected(), "Reconnect failed");
            closeNormally(client);
            server.close();
            server.close();
            require(!server.isListening(), "Listener stayed open after close");
            competing.listen();
            require(competing.isListening(), "Listener did not release its port");
        }

        void typedRoundTrip() {
            constexpr PacketTag<std::int64_t> reply_tag{"reply"};
            const PacketCollection requests({
                PacketSchema({{"tag", "request"}, {"type", types::VARINT}}),
                PacketSchema({{"tag", "notice"}, {"type", types::NONE}})
            });
            const PacketCollection replies({
                PacketSchema({{"tag", std::string(reply_tag.name)}, {"type", types::VARINT}})
            });

            std::promise<void> noticed, disconnected;
            auto notice_received = noticed.get_future();
            auto server_closed = disconnected.get_future();
            const int port = availablePort();
            Server server(serverSettings(port, requests, replies));
            server.on_connect([&](const server::ServerConnection& peer) {
                peer.on(requests.tag("notice"), [&noticed] { noticed.set_value(); });
                peer.on(requests.tag("request"), [peer, reply_tag](const Packet& packet) {
                    require(peer.send(reply_tag.name, std::get<std::int64_t>(packet.value) + 1),
                        "Could not queue typed reply");
                });
                peer.on_close([&disconnected] { disconnected.set_value(); });
            });
            server.listen();

            std::optional<std::int64_t> reply;
            std::optional<Packet> all_packets;
            Client client(clientSettings(port, requests, replies));
            auto& connection = client.connect();
            connection.on(reply_tag, [&reply](auto value) { reply = value; });
            connection.on_packet([&all_packets](const Packet& packet) { all_packets = packet; });

            requireThrows<std::invalid_argument>([&] { (void)connection.send("unknown"); }, "Unknown packet send was accepted");
            require(connection.send(requests.tag("notice")), "Could not send a packet without a payload");
            require(connection.send(requests.tag("request"), 41), "Could not send typed request");
            const auto response = connection.poll(wait_ms);
            require(response && response->kind == Connection::EventKind::Binary && reply == 42,
                "Typed handler did not receive reply value 42");
            require(all_packets && all_packets->tag == reply_tag.name && all_packets->value == PacketValue(std::int64_t{42}),
                "General handler did not receive the same decoded packet");
            require(notice_received.wait_for(2s) == std::future_status::ready, "Zero-argument handler did not run");

            closeNormally(client);
            require(server_closed.wait_for(2s) == std::future_status::ready, "Server disconnect callback did not run");
        }

        void malformedPacket() {
            const CapturedLog log;
            const PacketCollection requests({
                PacketSchema({{"tag", "request"}, {"type", types::VARINT}})
            });
            std::promise<void> disconnected;
            auto server_closed = disconnected.get_future();
            int received = 0;
            const int port = availablePort();
            Server server(serverSettings(port, requests));
            server.on_connect([&](const server::ServerConnection& peer) {
                peer.on_packet([&received](const Packet&) { ++received; });
                peer.on_close([&disconnected] { disconnected.set_value(); });
            });
            server.listen();

            Client client(clientSettings(port, requests));
            auto& connection = client.connect();
            require(connection.raw_send(PacketBytes{1, 128}), "Could not queue malformed test frame");
            require(server_closed.wait_for(2s) == std::future_status::ready, "Malformed packet did not close the connection");
            require(received == 0, "Malformed frame reached packet handlers");
            server.close();
            require(log.str().starts_with("SonicWS client poll failed:"), "Malformed packet did not produce a poll diagnostic");
        }

        struct TimerCounts {
            int once = 0;
            int repeated = 0;
            int cancelled = 0;
            int closed = 0;
            Connection::TimerId repeating_id = 0;
        };

        template<typename Peer>
        void scheduleTimers(Peer& peer, TimerCounts& counts) {
            const auto timeout = peer.timeout([&counts] { ++counts.once; }, 0);
            require(timeout != 0, "Open connection rejected a timeout");
            counts.repeating_id = peer.interval([&counts] { ++counts.repeated; }, 5);
            require(counts.repeating_id != 0, "Open connection rejected an interval");
            const auto cleared_timeout = peer.timeout([&counts] { ++counts.cancelled; }, 10000, true);
            const auto cleared_interval = peer.interval([&counts] { ++counts.cancelled; }, 10000, true);
            peer.clearTimeout(cleared_timeout);
            peer.clearInterval(cleared_interval);
            (void)peer.timeout([&counts] { ++counts.cancelled; }, 10000);
            (void)peer.timeout([&counts] { ++counts.closed; }, 10000, true);
            (void)peer.interval([&counts] { ++counts.closed; }, 10000, true);
        }
    }

    void connections() {
        lifecycle();
        typedRoundTrip();
        malformedPacket();
    }

    void timers() {
        TimerCounts server_counts, client_counts;
        std::promise<void> server_ready, disconnected;
        auto ready = server_ready.get_future();
        auto server_closed = disconnected.get_future();
        const int port = availablePort();
        Server server(serverSettings(port));
        server.on_connect([&](const server::ServerConnection& peer) {
            scheduleTimers(peer, server_counts);
            (void)peer.interval([&server_ready, &server_counts, signalled = false]() mutable {
                if (!signalled && server_counts.repeated >= 2) {
                    signalled = true;
                    server_ready.set_value();
                }
            }, 5);
            peer.on_close([&disconnected] { disconnected.set_value(); });
        });
        server.listen();

        Client client(clientSettings(port));
        auto& connection = client.connect();
        scheduleTimers(connection, client_counts);
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while ((client_counts.once == 0 || client_counts.repeated < 2) &&
               std::chrono::steady_clock::now() < deadline)
            (void)connection.poll(20);
        require(client_counts.once == 1 && client_counts.repeated >= 2, "Client timers did not fire");
        require(ready.wait_for(2s) == std::future_status::ready, "Server intervals did not fire");

        connection.clearInterval(client_counts.repeating_id);
        const auto repeated = client_counts.repeated;
        (void)connection.poll(25);
        require(client_counts.repeated == repeated, "Cleared interval kept firing");
        closeNormally(client);
        require(server_closed.wait_for(2s) == std::future_status::ready, "Timer test did not observe server disconnect");
        require(client_counts.closed == 2 && server_counts.closed == 2, "Close timers did not run exactly once");
        require(client_counts.cancelled == 0 && server_counts.cancelled == 0, "Cancelled timer fired");
        require(server_counts.once == 1 && server_counts.repeated >= 2, "Server timers did not fire as expected");
        require(connection.timeout([] {}, 0) == 0 && connection.interval([] {}, 1) == 0,
            "Closed connection accepted a timer");
    }

}
