#pragma once

#include "../engine/platform_services.h"

#include <utility>

namespace doodle::crypto {

// BCrypt ECC blobs: 8-byte little-endian {magic, cbKey}, followed by 32-byte
// big-endian X, Y, and (for private keys) D. Signatures are fixed-width r||s.
std::pair<platform::Bytes, platform::Bytes> generateEcdsaP256();
platform::Bytes signEcdsaP256(const platform::Bytes& payload, const platform::Bytes& privateBlob);

class OpenSslSignatureVerifier final : public platform::SignatureVerifier {
public:
    bool verify(const platform::Bytes& payload, const platform::Bytes& signature,
                const platform::Bytes& publicKey) const override;
};

}  // namespace doodle::crypto
