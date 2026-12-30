/* SPDX-License-Identifier: GPL-3.0-only */

// Cipher feedback with a segment of one byte (NIST SP 800-38A section 6.3, s = 8).

#include <corecrypto/ccmode_factory.h>
#include <stdbool.h>
#include <string.h>

// u holds the shift register, the output block, and the ECB key
static uint8_t* shift_register(struct _ccmode_cfb8_key* key) {
	return (uint8_t*)key->u;
}

static uint8_t* output_block(struct _ccmode_cfb8_key* key) {
	return (uint8_t*)(key->u + ccn_nof_size(key->ecb->block_size));
}

static ccecb_ctx* ecb_key(struct _ccmode_cfb8_key* key) {
	return (ccecb_ctx*)(key->u + 2 * ccn_nof_size(key->ecb->block_size));
}

int ccmode_cfb8_init(const struct ccmode_cfb8* cfb8, cccfb8_ctx* ctx, size_t rawkey_len, const void* rawkey, const void* iv) {
	struct _ccmode_cfb8_key* key = (struct _ccmode_cfb8_key*)ctx;
	key->ecb = cfb8->custom;

	const size_t block_size = key->ecb->block_size;
	if (iv)
		cc_copy(block_size, shift_register(key), iv);
	else
		cc_zero(block_size, shift_register(key));

	return key->ecb->init(key->ecb, ecb_key(key), rawkey_len, rawkey);
}

static int cfb8_crypt(struct _ccmode_cfb8_key* key, size_t nbytes, const uint8_t* in, uint8_t* out, bool encrypt) {
	const size_t block_size = key->ecb->block_size;
	uint8_t* const reg = shift_register(key);
	uint8_t* const block = output_block(key);

	for (size_t i = 0; i < nbytes; ++i) {
		const int status = key->ecb->ecb(ecb_key(key), 1, reg, block);
		if (status != CCERR_OK)
			return status;

		const uint8_t input = in[i];
		const uint8_t output = input ^ block[0];
		memmove(reg, reg + 1, block_size - 1);
		reg[block_size - 1] = encrypt ? output : input;
		out[i] = output;
	}

	return CCERR_OK;
}

int ccmode_cfb8_encrypt(cccfb8_ctx* ctx, size_t nbytes, const void* in, void* out) {
	return cfb8_crypt((struct _ccmode_cfb8_key*)ctx, nbytes, in, out, true);
}

int ccmode_cfb8_decrypt(cccfb8_ctx* ctx, size_t nbytes, const void* in, void* out) {
	return cfb8_crypt((struct _ccmode_cfb8_key*)ctx, nbytes, in, out, false);
}
