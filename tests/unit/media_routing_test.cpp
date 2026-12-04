#include "network/media_routing.h"
#include "../support/check.h"
#include <vector>

int main() {
    sockaddr_in alice{}, bob{}, carol{};
    alice.sin_addr.s_addr = 1; alice.sin_port = 10;
    bob.sin_addr.s_addr = 2; bob.sin_port = 20;
    carol.sin_addr.s_addr = 3; carol.sin_port = 30;
    media::ParticipantEndpoints endpoints{{1, {{11, alice}, {22, bob}}}, {2, {{33, carol}}}};
    TEST_CHECK(media::allowsMediaSource(endpoints, 1, 11, alice, false));
    TEST_CHECK(!media::allowsMediaSource(endpoints, 1, 11, bob, false));
    TEST_CHECK(!media::allowsMediaSource(endpoints, 2, 11, alice, false));
    auto wrongPort = alice; wrongPort.sin_port = 11;
    TEST_CHECK(!media::allowsMediaSource(endpoints, 1, 11, wrongPort, false));
    TEST_CHECK(media::allowsMediaSource(endpoints, 3, 44, alice, true));
    TEST_CHECK(!media::allowsMediaSource(endpoints, 3, 44, alice, false));
    std::vector<sockaddr_in> recipients;
    for (const auto& endpoint : media::mediaRecipients(endpoints, 1, 11)) recipients.push_back(endpoint);
    TEST_CHECK(recipients.size() == 1 && recipients.front().sin_addr.s_addr == bob.sin_addr.s_addr);
    TEST_CHECK(media::mediaRecipients(endpoints, 2, 33).empty());
    TEST_CHECK(media::mediaRecipients(endpoints, 999, 11).empty());
    endpoints.at(1).erase(22);
    TEST_CHECK(media::mediaRecipients(endpoints, 1, 11).empty());
}
