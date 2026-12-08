// The version probe: three answers, and a probe that fails is never a version.
#include "ProtoBytes.h"
#include "SampleFiles.h"
#include "protocol/version/VersionReader.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::version;
using namespace ubisum::tests;

namespace {

ProbedVersion probe(const Bytes& payload)
{
    return VersionReader::read(payload);
}

} // namespace

// v from the payloads of both directions' vectors.
TEST(VersionReader, ReadsVFromTheVectors) {
    for (const char* vector : {"vectors/batch-envelope.json", "vectors/reply-envelope.json"})
    {
        SCOPED_TRACE(vector);
        const ProbedVersion version = probe(jsonHex(readSampleText(vector), "payload"));
        EXPECT_EQ(version.kind, ProbedVersion::Kind::Set);
        EXPECT_EQ(version.v, 1u);
    }
}

// A v2 message with other fields after field 1 decodes: its v is read.
TEST(VersionReader, ReadsAForeignVersion) {
    const ProbedVersion version = probe(concat({uintField(1, 2), lenField(20, {0x01, 0x02}), uintField(21, 7)}));
    EXPECT_EQ(version.kind, ProbedVersion::Kind::Set);
    EXPECT_EQ(version.v, 2u);
}

// The field order does not matter.
TEST(VersionReader, ReadsVAfterOtherFields) {
    const ProbedVersion version = probe(concat({uintField(4, 17), uintField(1, 1)}));
    EXPECT_EQ(version.kind, ProbedVersion::Kind::Set);
    EXPECT_EQ(version.v, 1u);
}

TEST(VersionReader, NoV) {
    EXPECT_EQ(probe(uintField(4, 17)).kind, ProbedVersion::Kind::NotSet);
    EXPECT_EQ(probe({}).kind, ProbedVersion::Kind::NotSet);
}

// G-5: a broken field after v, or before it, does not decode; the v already
// read is not used.
TEST(VersionReader, BrokenBytesAreNotAVersion) {
    EXPECT_EQ(probe({0x08, 0x01, 0x4a, 0x05, 0x08}).kind, ProbedVersion::Kind::DoesNotDecode);
    EXPECT_EQ(probe({0x4a, 0x05, 0x08, 0x08, 0x01}).kind, ProbedVersion::Kind::DoesNotDecode);
    EXPECT_EQ(probe({0x08}).kind, ProbedVersion::Kind::DoesNotDecode);
    EXPECT_EQ(probe({0x08, 0x01, 0x10}).kind, ProbedVersion::Kind::DoesNotDecode);
}
