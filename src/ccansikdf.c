/* SPDX-License-Identifier: GPL-3.0-only */

#include <corecrypto/ccansikdf.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/cc_priv.h>

// The key derivation function of ANSI X9.63, as in SEC 1 version 2 section 3.6.1:
// K = Hash(Z | 1 | SharedInfo) | Hash(Z | 2 | SharedInfo) | ..., with a counter of 32 bits, big-endian.
int ccansikdf_x963(const struct ccdigest_info* di, const size_t Z_len, const unsigned char* Z, const size_t sharedinfo_byte_len,
                   const void* sharedinfo, const size_t key_len, uint8_t* key) {
	if (key_len / di->output_size >= UINT32_MAX)
		return CCERR_PARAMETER;

	ccdigest_di_decl(di, ctx);
	uint8_t hash[di->output_size];
	uint32_t counter = 1;
	for (size_t done = 0; done < key_len; ++counter) {
		uint8_t counter_bytes[4];
		CC_STORE32_BE(counter, counter_bytes);
		ccdigest_init(di, ctx);
		ccdigest_update(di, ctx, Z_len, Z);
		ccdigest_update(di, ctx, sizeof counter_bytes, counter_bytes);
		if (sharedinfo_byte_len > 0)
			ccdigest_update(di, ctx, sharedinfo_byte_len, sharedinfo);
		ccdigest_final(di, ctx, hash);

		const size_t part = key_len - done < sizeof hash ? key_len - done : sizeof hash;
		cc_copy(part, key + done, hash);
		done += part;
	}
	ccdigest_di_clear(di, ctx);
	cc_clear(sizeof hash, hash);
	return CCERR_OK;
}
