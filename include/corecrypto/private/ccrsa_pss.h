/* The parts of ccrsa_verify.c that the encodings in ccrsa_padding.c use, too. Nothing here is exported. */
#ifndef CC_PRIVATE_CCRSA_PSS_H
#define CC_PRIVATE_CCRSA_PSS_H

#include <corecrypto/ccdigest.h>
#include <stdbool.h>

__attribute__((visibility("hidden")))
void ccrsa_mgf1_xor(const struct ccdigest_info *di, const uint8_t *seed, size_t seed_len, uint8_t *out, size_t out_len);

__attribute__((visibility("hidden")))
bool ccrsa_pss_encoding_matches(const struct ccdigest_info *di, const struct ccdigest_info *mgf_di,
		const uint8_t *digest, size_t salt_len, uint8_t *em, size_t em_len, size_t em_bits);

#endif
