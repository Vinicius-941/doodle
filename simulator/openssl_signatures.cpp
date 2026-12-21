#include "openssl_signatures.h"

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>
#include <openssl/sha.h>

#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>

namespace doodle::crypto {
namespace {
constexpr std::uint32_t kPublicMagic = 0x31534345;  // BCRYPT_ECDSA_PUBLIC_P256_MAGIC ('ECS1')
constexpr std::uint32_t kPrivateMagic = 0x32534345; // BCRYPT_ECDSA_PRIVATE_P256_MAGIC ('ECS2')
constexpr std::size_t kCoordinateBytes = 32;
using Key = std::unique_ptr<EC_KEY, decltype(&EC_KEY_free)>;
using Point = std::unique_ptr<EC_POINT, decltype(&EC_POINT_free)>;
using Number = std::unique_ptr<BIGNUM, decltype(&BN_free)>;
using Sig = std::unique_ptr<ECDSA_SIG, decltype(&ECDSA_SIG_free)>;

void appendU32(platform::Bytes& out, std::uint32_t v) {
    for (int i=0;i<4;++i) out.push_back(static_cast<std::uint8_t>((v>>(i*8))&0xff));
}
std::uint32_t readU32(const platform::Bytes& b, std::size_t at) {
    if (b.size() < at+4) throw std::runtime_error("blob de chave truncado");
    return std::uint32_t(b[at]) | (std::uint32_t(b[at+1])<<8) | (std::uint32_t(b[at+2])<<16) | (std::uint32_t(b[at+3])<<24);
}
void appendNumber(platform::Bytes& out, const BIGNUM* n) {
    const auto at=out.size(); out.resize(at+kCoordinateBytes);
    if (BN_bn2binpad(n, out.data()+at, int(kCoordinateBytes)) != int(kCoordinateBytes)) throw std::runtime_error("falha ao exportar chave P-256");
}
Number importNumber(const platform::Bytes& b, std::size_t at) {
    if (b.size() < at+kCoordinateBytes) throw std::runtime_error("blob de chave truncado");
    return Number(BN_bin2bn(b.data()+at, int(kCoordinateBytes), nullptr), BN_free);
}
Key newKey() {
    Key key(EC_KEY_new_by_curve_name(NID_X9_62_prime256v1), EC_KEY_free);
    if (!key) throw std::runtime_error("OpenSSL não criou chave P-256");
    return key;
}
Key importKey(const platform::Bytes& blob, bool privateKey) {
    const std::size_t expected=8+(privateKey?3:2)*kCoordinateBytes;
    if(blob.size()!=expected || readU32(blob,0)!=(privateKey?kPrivateMagic:kPublicMagic) || readU32(blob,4)!=32)
        throw std::runtime_error("blob BCrypt P-256 inválido");
    auto key=newKey();
    auto x=importNumber(blob,8), y=importNumber(blob,40);
    Point point(EC_POINT_new(EC_KEY_get0_group(key.get())), EC_POINT_free);
    if(!point || EC_POINT_set_affine_coordinates(EC_KEY_get0_group(key.get()),point.get(),x.get(),y.get(),nullptr)!=1 || EC_KEY_set_public_key(key.get(),point.get())!=1)
        throw std::runtime_error("coordenadas P-256 inválidas");
    if(privateKey) {
        auto d=importNumber(blob,72);
        if(EC_KEY_set_private_key(key.get(),d.get())!=1) throw std::runtime_error("privada P-256 inválida");
    }
    if(EC_KEY_check_key(key.get())!=1) throw std::runtime_error("chave P-256 inválida");
    return key;
}
platform::Bytes exportKey(const EC_KEY* key, bool privateKey) {
    platform::Bytes out; out.reserve(8+(privateKey?96:64));
    appendU32(out,privateKey?kPrivateMagic:kPublicMagic); appendU32(out,32);
    Number x(BN_new(),BN_free), y(BN_new(),BN_free);
    if(!x||!y||EC_POINT_get_affine_coordinates(EC_KEY_get0_group(key),EC_KEY_get0_public_key(key),x.get(),y.get(),nullptr)!=1) throw std::runtime_error("falha ao exportar coordenadas P-256");
    appendNumber(out,x.get()); appendNumber(out,y.get());
    if(privateKey) { const BIGNUM* d=EC_KEY_get0_private_key(key); if(!d) throw std::runtime_error("chave privada ausente"); appendNumber(out,d); }
    return out;
}
platform::Bytes rawSignature(const ECDSA_SIG* sig) {
    platform::Bytes out; out.reserve(64); appendNumber(out,ECDSA_SIG_get0_r(sig)); appendNumber(out,ECDSA_SIG_get0_s(sig)); return out;
}
Sig importSignature(const platform::Bytes& raw) {
    if(raw.size()!=64) throw std::runtime_error("assinatura P-256 deve ter 64 bytes");
    Number r(BN_bin2bn(raw.data(),32,nullptr),BN_free), s(BN_bin2bn(raw.data()+32,32,nullptr),BN_free);
    Sig sig(ECDSA_SIG_new(),ECDSA_SIG_free);
    if(!r||!s||!sig||ECDSA_SIG_set0(sig.get(),r.release(),s.release())!=1) throw std::runtime_error("assinatura P-256 inválida");
    return sig;
}
std::array<unsigned char,SHA256_DIGEST_LENGTH> digest(const platform::Bytes& payload) {
    std::array<unsigned char,SHA256_DIGEST_LENGTH> result{};
    SHA256(payload.data(),payload.size(),result.data()); return result;
}
} // namespace

std::pair<platform::Bytes,platform::Bytes> generateEcdsaP256() {
    auto key=newKey(); if(EC_KEY_generate_key(key.get())!=1) throw std::runtime_error("falha ao gerar chave P-256");
    return {exportKey(key.get(),true),exportKey(key.get(),false)};
}

platform::Bytes signEcdsaP256(const platform::Bytes& payload,const platform::Bytes& privateBlob) {
    auto key=importKey(privateBlob,true); auto hash=digest(payload);
    Sig sig(ECDSA_do_sign(hash.data(),int(hash.size()),key.get()),ECDSA_SIG_free);
    if(!sig) throw std::runtime_error("falha ao assinar com P-256"); return rawSignature(sig.get());
}

bool OpenSslSignatureVerifier::verify(const platform::Bytes& payload,const platform::Bytes& signature,const platform::Bytes& publicKey) const {
    try { auto key=importKey(publicKey,false); auto sig=importSignature(signature); auto hash=digest(payload); return ECDSA_do_verify(hash.data(),int(hash.size()),sig.get(),key.get())==1; }
    catch(...) { return false; }
}
} // namespace doodle::crypto
