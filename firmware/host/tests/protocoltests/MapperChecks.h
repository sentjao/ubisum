#pragma once
#include <gtest/gtest.h>
#include <optional>

// The checks every enum mapper's table test makes.
namespace ubisum::tests {

// Every row both ways; the writer side never produces 0 (UNSPECIFIED).
template <typename Mapper, typename Table>
void expectBothWays(const Table& table)
{
    for (const auto& [internal, onWire] : table)
    {
        EXPECT_EQ(Mapper::toWire(internal), onWire) << "internal " << static_cast<int>(internal);
        EXPECT_NE(static_cast<int>(Mapper::toWire(internal)), 0) << "UNSPECIFIED written";
        EXPECT_EQ(Mapper::fromWire(onWire), internal) << "wire " << static_cast<int>(onWire);
    }
}

// 0 (UNSPECIFIED) and a number this firmware does not know read as unknown.
template <typename Mapper, typename Wire>
void expectUnknownReadAsNothing()
{
    EXPECT_EQ(Mapper::fromWire(static_cast<Wire>(0)), std::nullopt) << "UNSPECIFIED";
    EXPECT_EQ(Mapper::fromWire(static_cast<Wire>(99)), std::nullopt) << "a number this firmware does not know";
}

} // namespace ubisum::tests
