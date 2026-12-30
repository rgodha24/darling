/* SPDX-License-Identifier: GPL-3.0-only */

// X25519 (RFC 7748), with the constant time arithmetic vendored in src/pqc/x25519.

#include <corecrypto/ccec25519.h>
#include <corecrypto/cc_error.h>

void x25519_public_from_private(uint8_t out_public_value[32], const uint8_t private_key[32]);
void x25519_scalar_mult(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);

// RFC 7748 section 6.1: a result of zeros means the peer sent a point of small order, and the secret is no secret
int cccurve25519(ccec25519key shared_secret, ccec25519secretkey private_key, ccec25519pubkey public_key) {
	uint8_t any = 0;
	x25519_scalar_mult(shared_secret, private_key, public_key);
	for (size_t i = 0; i < sizeof(ccec25519key); ++i)
		any |= shared_secret[i];
	return any != 0 ? CCERR_OK : CCERR_PARAMETER;
}

int cccurve25519_make_key_pair(struct ccrng_state* rng, ccec25519pubkey public_key, ccec25519secretkey private_key) {
	const int status = ccrng_generate(rng, sizeof(ccec25519secretkey), private_key);
	if (status != 0)
		return status;
	x25519_public_from_private(public_key, private_key);
	return CCERR_OK;
}
