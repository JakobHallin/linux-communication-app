#include "../support/room_media_test_support.h"

using namespace test::rooms;

int main() {
    return test::run("Phase 8 five-client multi-room acceptance", [] {
        test::RunningServer fixture;
        test::require(test::waitFor([&] { return fixture.server.port() != 0; }), "Server startup");
        std::array<std::unique_ptr<Peer>, 5> peers;
        for (unsigned i = 0; i < peers.size(); ++i) {
            peers[i] = std::make_unique<Peer>(fixture.server.port(), "Peer" + std::to_string(i));
        }
        test::require(peers[0]->control.createRoom("gaming"), "Create second room");
        peers[0]->expect("ROOM_CREATED 2 gaming");
        std::array<unsigned, 5> rooms{1, 1, 2, 2, 2};
        for (unsigned i = 0; i < peers.size(); ++i) {
            peers[i]->join(rooms[i], rooms[i] == 1 ? "general" : "gaming");
            peers[i]->registerMedia(rooms[i]);
        }
        const auto round = [&] {
            for (unsigned sender = 0; sender < peers.size(); ++sender) {
                auto& source = *peers[sender];
                test::require(source.control.sendMessage("round"), "Send text");
                source.sendAudio(source.audioPacket());
                const auto expected = source.frame(sender % 2 == 0);
                source.sendVideo(expected);
                for (unsigned receiver = 0; receiver < peers.size(); ++receiver) {
                    auto& peer = *peers[receiver];
                    if (sender != receiver && rooms[sender] == rooms[receiver]) {
                        peer.expect("FROM Peer" + std::to_string(sender) + " round");
                        const auto packet = media::deserializeAudioPacket(peer.audio.receive());
                        test::require(packet && packet->sessionId == rooms[receiver] &&
                                      packet->senderId == source.identity.senderId, "Audio recipient");
                        media::VideoFrameReassembler assembler;
                        std::optional<media::VideoFrame> frame;
                        for (std::size_t n = 0; n < media::serializeVideoFrameDatagrams(expected).size(); ++n)
                            frame = assembler.accept(peer.video.receive());
                        test::require(frame && frame->sessionId == rooms[receiver] &&
                                      frame->senderId == source.identity.senderId &&
                                      frame->payload == expected.payload, "Webcam/screen recipient");
                    }
                    peer.quiet("No cross-room or duplicate media");
                    test::require(!peer.control.receiveLine(20), "No cross-room or duplicate text");
                }
            }
        };
        round();
        peers[2]->join(1, "general");
        rooms[2] = 1;
        peers[2]->registerMedia(1);
        round();
        peers[4]->control.close();
        test::require(test::waitFor([&] { return fixture.server.activeConnectionCount() == 4; }),
                      "Abrupt disconnect removes fifth client");
        test::require(peers[4]->control.connectToServer() && peers[4]->control.sendName("Peer4"),
                      "Reconnect fifth client");
        peers[4]->expect("WELCOME Peer4");
        rooms[4] = 1;
        peers[4]->registerMedia(1);
        round();
    });
}
