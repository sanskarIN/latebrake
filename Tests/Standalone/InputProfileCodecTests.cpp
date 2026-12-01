#include "InputControlTestFixtures.h"
#include "Input/ControlProfileCodec.h"

#include <cstdlib>
#include <iostream>
#include <span>

namespace
{
using namespace latebrake;
using namespace input_test;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputProfileCodec: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void RewriteChecksum(std::vector<std::uint8_t>& bytes)
{
    Require(bytes.size() >= 4, "checksum fixture length");
    const auto checksum =
        control_profile_codec_detail::Fnv1a32(
            std::span<const std::uint8_t>(
                bytes.data(), bytes.size() - 4));
    const auto offset = bytes.size() - 4;
    for (unsigned i = 0; i < 4; ++i)
    {
        bytes[offset + i] =
            static_cast<std::uint8_t>((checksum >> (8u * i)) & 0xffu);
    }
}

void RoundTrip()
{
    auto source = Profile(77, "Wheel profile");
    source.Steering.InnerDeadzone = 0.11;
    source.Steering.Exponent = 1.35;
    source.Throttle.Deadzone = 0.07;
    source.Accessibility =
        MakeAccessibilityPreset(AccessibilityPreset::Readability);
    source.Accessibility.MenuHoldSeconds = 0.45;
    Require(ValidateControlProfile(source).Valid(), "source valid");

    const auto first = EncodeControlProfile(source);
    const auto second = EncodeControlProfile(source);
    Require(first.Receipt.Valid && second.Receipt.Valid,
            "encode valid");
    Require(first.Bytes == second.Bytes,
            "deterministic byte encoding");
    Require(first.Bytes.size() < MaximumControlProfileArchiveBytes,
            "bounded archive");

    ControlProfile decoded;
    const auto receipt = DecodeControlProfile(first.Bytes, decoded);
    Require(receipt.Valid && receipt.Imported, "decode valid");
    Require(decoded.Imported, "import marker");
    Require(decoded.ProfileId == source.ProfileId &&
            decoded.Revision == source.Revision &&
            decoded.Name() == source.Name(),
            "identity preserved");
    Require(decoded.Bindings.Size() == source.Bindings.Size(),
            "bindings preserved");
    Require(decoded.Steering.InnerDeadzone ==
            source.Steering.InnerDeadzone,
            "steering calibration preserved");
    Require(decoded.Accessibility.TextScale ==
            source.Accessibility.TextScale,
            "accessibility preserved");
    Require(ValidateControlProfile(decoded).Valid(),
            "decoded profile validates");
}

void CorruptionFailsClosed()
{
    auto encoded = EncodeControlProfile(Profile());
    Require(encoded.Receipt.Valid, "fixture encode");

    auto corrupt = encoded.Bytes;
    corrupt[20] ^= 0x44;
    ControlProfile out;
    auto receipt = DecodeControlProfile(corrupt, out);
    Require(!receipt.Valid &&
            receipt.Failure ==
                ControlProfileArchiveFailure::InvalidChecksum,
            "payload corruption rejected");

    corrupt = encoded.Bytes;
    corrupt[0] = 'X';
    RewriteChecksum(corrupt);
    receipt = DecodeControlProfile(corrupt, out);
    Require(!receipt.Valid &&
            receipt.Failure == ControlProfileArchiveFailure::WrongMagic,
            "wrong magic rejected after valid checksum");

    corrupt = encoded.Bytes;
    corrupt[8] = 2;
    corrupt[9] = 0;
    corrupt[10] = 0;
    corrupt[11] = 0;
    RewriteChecksum(corrupt);
    receipt = DecodeControlProfile(corrupt, out);
    Require(!receipt.Valid &&
            receipt.Failure ==
                ControlProfileArchiveFailure::UnsupportedArchiveVersion,
            "future archive rejected");

    corrupt = encoded.Bytes;
    corrupt.pop_back();
    receipt = DecodeControlProfile(corrupt, out);
    Require(!receipt.Valid, "truncated checksum rejected");

    corrupt.assign(MaximumControlProfileArchiveBytes + 1, 0);
    receipt = DecodeControlProfile(corrupt, out);
    Require(!receipt.Valid, "oversized archive rejected");
}

void InvalidSourceCannotEncode()
{
    auto invalid = Profile();
    invalid.ProfileId = 0;
    const auto encoded = EncodeControlProfile(invalid);
    Require(!encoded.Receipt.Valid &&
            encoded.Receipt.Failure ==
                ControlProfileArchiveFailure::InvalidProfile,
            "invalid source profile denied");
}
} // namespace

int main()
{
    RoundTrip();
    CorruptionFailsClosed();
    InvalidSourceCannotEncode();
    std::cout << "Control profile codec tests passed.\n";
    return EXIT_SUCCESS;
}
