#include <gtest/gtest.h>

#include "gc/hal/protocol.hpp"

using namespace gc;
using namespace gc::protocol;

TEST(Crc8, ValeurDeReference) {
    // CRC-8 (poly 0x07, init 0) de "123456789" = 0xF4 (valeur de contrôle publiée)
    const std::uint8_t data[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    EXPECT_EQ(crc8(data, sizeof(data)), 0xF4);
}

TEST(Protocol, EncodageDUneTrame) {
    const auto bytes = encode(makeSetPower(2, 7));
    const std::uint8_t body[] = {SetPower, 2, 2, 7};
    EXPECT_EQ(bytes, (std::vector<std::uint8_t>{kStart, SetPower, 2, 2, 7, crc8(body, 4)}));
}

TEST(Protocol, AllerRetourDUnEtat) {
    const ZoneStatus in{-12.3, false, true};
    FrameDecoder d;
    std::optional<Frame> out;
    for (auto b : encode(makeStatus(3, in))) out = d.feed(b);
    ASSERT_TRUE(out);
    const auto st = parseStatus(*out, 3);
    ASSERT_TRUE(st);
    EXPECT_DOUBLE_EQ(st->temperatureC, -12.3);
    EXPECT_FALSE(st->panPresent);
    EXPECT_TRUE(st->overTemperature);
    EXPECT_FALSE(parseStatus(*out, 2)) << "réponse d'une autre zone refusée";
}

TEST(FrameDecoder, IgnoreLeBruitEtSeResynchronise) {
    FrameDecoder d;
    std::vector<std::uint8_t> stream{0x00, 0x13, 0x37};
    auto bad = encode(makeAck(1, 4));
    bad.back() ^= 0x01;  // CRC faux
    stream.insert(stream.end(), bad.begin(), bad.end());
    const auto good = encode(makeAck(1, 5));
    stream.insert(stream.end(), good.begin(), good.end());

    std::vector<Frame> frames;
    for (auto b : stream)
        if (auto f = d.feed(b)) frames.push_back(*f);
    ASSERT_EQ(frames.size(), 1u);
    EXPECT_EQ(frames[0], makeAck(1, 5));
    EXPECT_EQ(d.crcErrors(), 1u);
}

TEST(FrameDecoder, RefuseUneLongueurImpossible) {
    FrameDecoder d;
    for (std::uint8_t b : {kStart, std::uint8_t{0x01}, std::uint8_t{200}}) EXPECT_FALSE(d.feed(b));
    std::optional<Frame> out;
    for (auto b : encode(makeGetStatus(0))) out = d.feed(b);
    EXPECT_TRUE(out);
}

TEST(FrameDecoder, TrameSansDonnees) {
    FrameDecoder d;
    std::optional<Frame> out;
    for (auto b : encode(Frame{0x10, {}})) out = d.feed(b);
    ASSERT_TRUE(out);
    EXPECT_TRUE(out->payload.empty());
}
