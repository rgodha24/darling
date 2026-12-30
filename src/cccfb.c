/* SPDX-License-Identifier: GPL-3.0-only */

// Cipher feedback with a segment as wide as the block (NIST SP 800-38A section 6.3), over any number of bytes a call.

#include <corecrypto/ccmode_factory.h>
#include <stdbool.h>

// u holds the feedback block, the keystream block made from it, and the ECB key
static uint8_t* feedback_block(struct _ccmode_cfb_key* key) {
	return (uint8_t*)key->u;
}

static uint8_t* keystream_block(struct _ccmode_cfb_key* key) {
	return (uint8_t*)(key->u + ccn_nof_size(key->ecb->block_size));
}

static ccecb_ctx* ecb_key(struct _ccmode_cfb_key* key) {
	return (ccecb_ctx*)(key->u + 2 * ccn_nof_size(key->ecb->block_size));
}

int ccmode_cfb_init(const struct ccmode_cfb* cfb, cccfb_ctx* ctx, size_t rawkey_len, const void* rawkey, const void* iv) {
	struct _ccmode_cfb_key* key = (struct _ccmode_cfb_key*)ctx;
	key->ecb = cfb->custom;
	key->pad_len = 0;

	const size_t block_size = key->ecb->block_size;
	if (iv)
		cc_copy(block_size, feedback_block(key), iv);
	else
		cc_zero(block_size, feedback_block(key));

	return key->ecb->init(key->ecb, ecb_key(key), rawkey_len, rawkey);
}

static int cfb_crypt(struct _ccmode_cfb_key* key, size_t nbytes, const uint8_t* in, uint8_t* out, bool encrypt) {
	const size_t block_size = key->ecb->block_size;
	uint8_t* const feedback = feedback_block(key);
	uint8_t* const keystream = keystream_block(key);

	for (size_t i = 0; i < nbytes; ++i) {
		if (key->pad_len == 0) {
			const int status = key->ecb->ecb(ecb_key(key), 1, feedback, keystream);
			if (status != CCERR_OK)
				return status;
			key->pad_len = block_size;
		}

		const size_t at = block_size - key->pad_len;
		const uint8_t input = in[i];
		const uint8_t output = input ^ keystream[at];
		feedback[at] = encrypt ? output : input;
		out[i] = output;
		--key->pad_len;
	}

	return CCERR_OK;
}

int ccmode_cfb_encrypt(cccfb_ctx* ctx, size_t nbytes, const void* in, void* out) {
	return cfb_crypt((struct _ccmode_cfb_key*)ctx, nbytes, in, out, true);
}

int ccmode_cfb_decrypt(cccfb_ctx* ctx, size_t nbytes, const void* in, void* out) {
	return cfb_crypt((struct _ccmode_cfb_key*)ctx, nbytes, in, out, false);
}
