#include "../simulator/openssl_signatures.h"

#include <stdexcept>

int main() {
    using namespace doodle;
    auto [privateKey, publicKey] = crypto::generateEcdsaP256();
    if (privateKey.size() != 104 || publicKey.size() != 72) throw std::runtime_error("BCrypt P-256 blob size mismatch");
    // BCrypt magic DWORDs are little-endian: ECS2 private, ECS1 public.
    if (privateKey[0] != 'E' || privateKey[1] != 'C' || privateKey[2] != 'S' || privateKey[3] != '2' ||
        publicKey[0] != 'E' || publicKey[1] != 'C' || publicKey[2] != 'S' || publicKey[3] != '1')
        throw std::runtime_error("BCrypt P-256 blob magic mismatch");
    platform::Bytes payload{'D','o','o','d','l','e',' ','P','2','5','6'};
    auto sig = crypto::signEcdsaP256(payload, privateKey);
    if (sig.size() != 64) throw std::runtime_error("BCrypt signature must be raw r||s");
    crypto::OpenSslSignatureVerifier verifier;
    if (!verifier.verify(payload, sig, publicKey)) throw std::runtime_error("generated BCrypt-compatible vector did not verify");
    payload[0] ^= 1;
    if (verifier.verify(payload, sig, publicKey)) throw std::runtime_error("tampered payload verified");
}
