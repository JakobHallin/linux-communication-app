#pragma once

#include <filesystem>
#include <fstream>
#include <thread>

// Files coordinate test stages only. All application text/audio crosses the
// real TCP/UDP bridge; each run gets its own disposable shared directory.
namespace network_test {
class Stages {
public:
    Stages(std::string directory, std::string role)
        : directory_(std::move(directory)), role_(std::move(role)) {}
    void publish(const std::string& key, std::uint32_t value = 0) {
        const auto target = directory_ / key;
        const auto temporary = target.string() + ".tmp";
        std::ofstream out(temporary);
        out << value << '\n';
        out.close();
        require(bool(out), "write stage marker");
        std::filesystem::rename(temporary, target);
    }
    bool exists(const std::string& key) const { return std::filesystem::exists(directory_ / key); }
    std::uint32_t read(const std::string& key) const {
        std::uint32_t value = 0;
        std::ifstream in(directory_ / key);
        in >> value;
        require(bool(in) && value != 0, "read participant identity");
        return value;
    }
    bool complete(const std::string& stage) const {
        for (const auto* role : {"Alice", "Bob", "Carol"})
            if (!exists(stage + "-" + role)) return false;
        return true;
    }
    void barrier(const std::string& stage) {
        publish(stage + "-" + role_);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!complete(stage)) {
            if (std::chrono::steady_clock::now() >= deadline)
                throw std::runtime_error("stage timeout: " + stage);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
private:
    std::filesystem::path directory_;
    std::string role_;
};

inline void awaitLine(client::TextClient& tcp, const std::string& expected) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline)
        if (tcp.receiveLine(50) == expected) return;
    throw std::runtime_error("missing control reply: " + expected);
}

inline void restart(client::TextClient& tcp, int udp, std::uint16_t localPort,
                    const sockaddr_in& relay, client::VoiceReady identity,
                    const std::string& name,
                    const std::vector<std::uint8_t>& payload, const std::string& directory) {
    Stages stages(directory, name);
    stages.publish("identity-" + name, identity.senderId);
    if (name != "Alice") {
        require(tcp.watchRoom(true), "subscribe before disconnect");
        awaitLine(tcp, "ROOM_WATCHING");
    }
    stages.barrier("watching");
    const auto oldAlice = stages.read("identity-Alice");
    const auto bob = stages.read("identity-Bob");
    if (name == "Alice") tcp.close();
    else awaitLine(tcp, "ROOM_EVENT " + std::to_string(identity.sessionId) +
                        " LEFT " + std::to_string(oldAlice) + " Alice");
    stages.barrier("disconnected");

    auto window = [&](const std::string& phase, std::uint32_t sequenceBase,
                      const std::set<std::uint32_t>& expectedAudio, bool connected) {
        stages.barrier(phase + "-start");
        const auto start = std::chrono::steady_clock::now();
        auto nextSend = start;
        std::uint32_t sequence = sequenceBase;
        std::set<std::uint32_t> heard;
        std::set<std::string> text;
        std::map<std::uint32_t, media::OpusCodec> decoders;
        bool marked = false;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            require(now - start < std::chrono::seconds(10), "restart traffic deadline");
            if (now >= nextSend) {
                auto send = [&](std::uint32_t sender) {
                    const auto bytes = media::serializeAudioPacket({identity.sessionId, sender, sequence, payload});
                    require(sendto(udp, bytes.data(), bytes.size(), 0,
                        reinterpret_cast<const sockaddr*>(&relay), sizeof(relay)) ==
                        static_cast<ssize_t>(bytes.size()), "restart send audio");
                };
                if (name == "Alice") send(oldAlice); // Deliberately replay revoked identity.
                if (name == "Bob" || (name == "Alice" && connected)) send(identity.senderId);
                if (connected) require(tcp.sendMessage(phase), "restart send text");
                ++sequence;
                nextSend = now + std::chrono::milliseconds(20);
            }
            if (connected) {
                const auto line = tcp.receiveLine(1);
                for (const auto* peer : {"Alice", "Bob", "Carol"})
                    if (peer != name && (phase != "gap" || std::string(peer) != "Alice") &&
                        line == "FROM " + std::string(peer) + " " + phase) text.insert(peer);
            }
            pollfd descriptor{udp, POLLIN, 0};
            require(poll(&descriptor, 1, 5) >= 0, "restart poll audio");
            if (descriptor.revents & POLLIN) {
                std::vector<std::uint8_t> bytes(media::maximumAudioPacketBytes);
                sockaddr_in source{};
                socklen_t length = sizeof(source);
                const auto count = recvfrom(udp, bytes.data(), bytes.size(), 0,
                    reinterpret_cast<sockaddr*>(&source), &length);
                require(count > 0, "restart receive audio");
                require(source.sin_addr.s_addr == relay.sin_addr.s_addr &&
                        source.sin_port == relay.sin_port, "restart relay endpoint");
                bytes.resize(count);
                const auto packet = media::deserializeAudioPacket(bytes);
                require(packet.has_value(), "restart parse audio");
                // Ignore datagrams already in flight from the preceding stage.
                if (packet->sequence >= sequenceBase) {
                    require(packet->sessionId == identity.sessionId, "restart session");
                    require(packet->senderId != oldAlice, "revoked Alice identity was forwarded");
                    require(expectedAudio.contains(packet->senderId), "unexpected restart recipient/sender");
                    const auto decoded = decoders[packet->senderId].decode(packet->payload);
                    require(decoded.has_value(), "restart decode Opus");
                    bool audible = false;
                    for (auto sample : *decoded) audible |= std::abs(static_cast<int>(sample)) > 20;
                    require(audible, "restart non-silent audio");
                    heard.insert(packet->senderId);
                }
            }
            const std::size_t expectedText = connected ? (phase == "gap" ? 1 : 2) : 0;
            if (!marked && now - start >= std::chrono::milliseconds(500) &&
                heard == expectedAudio && text.size() == expectedText) {
                stages.publish(phase + "-done-" + name);
                marked = true;
            }
            if (marked && stages.complete(phase + "-done")) break;
        }
        stages.barrier(phase + "-finished");
    };
    window("gap", 10000, name == "Carol" ? std::set<std::uint32_t>{bob} :
           std::set<std::uint32_t>{}, name != "Alice");
    if (name == "Alice") {
        require(tcp.connectToServer() && tcp.sendName(name), "reconnect TCP");
        awaitLine(tcp, "WELCOME Alice");
        const auto fresh = tcp.registerVoice(localPort, 2000);
        require(fresh && fresh->senderId != oldAlice && fresh->sessionId == identity.sessionId &&
                fresh->mediaPort == identity.mediaPort, "reconnect new media identity");
        identity = *fresh;
        stages.publish("new-Alice", identity.senderId);
    }
    stages.barrier("reconnected");
    const auto newAlice = stages.read("new-Alice");
    std::set<std::uint32_t> expected{bob, newAlice};
    expected.erase(identity.senderId);
    window("restored", 20000, expected, true);
    std::cout << name << ": PASS disconnect, revoked sender/recipient, continuing text/audio, reconnect new identity\n";
}
}
