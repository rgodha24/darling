/* SPDX-License-Identifier: GPL-3.0-only */

// Output feedback (NIST SP 800-38A section 6.4), over any number of bytes a call.

#include <corecrypto/ccmode_factory.h>

// u holds the output block and the ECB key
static uint8_t* output_block(struct _ccmode_ofb_key* key) {
	return (uint8_t*)key->u;
}

static ccecb_ctx* ecb_key(struct _ccmode_ofb_key* key) {
	return (ccecb_ctx*)(key->u + ccn_nof_size(key->ecb->block_size));
}

int ccmode_ofb_init(const struct ccmode_ofb* ofb, ccofb_ctx* ctx, size_t rawkey_len, const void* rawkey, const void* iv) {
	struct _ccmode_ofb_key* key = (struct _ccmode_ofb_key*)ctx;
	key->ecb = ofb->custom;
	key->pad_len = 0;

	const size_t block_size = key->ecb->block_size;
	if (iv)
		cc_copy(block_size, output_block(key), iv);
	else
		cc_zero(block_size, output_block(key));

	return key->ecb->init(key->ecb, ecb_key(key), rawkey_len, rawkey);
}

int ccmode_ofb_crypt(ccofb_ctx* ctx, size_t nbytes, const void* in, void* out) {
	struct _ccmode_ofb_key* key = (struct _ccmode_ofb_key*)ctx;
	const size_t block_size = key->ecb->block_size;
	uint8_t* const block = output_block(key);
	const uint8_t* input = in;
	uint8_t* output = out;

	for (size_t i = 0; i < nbytes; ++i) {
		if (key->pad_len == 0) {
			const int status = key->ecb->ecb(ecb_key(key), 1, block, block);
			if (status != CCERR_OK)
				return status;
			key->pad_len = block_size;
		}
		output[i] = input[i] ^ block[block_size - key->pad_len];
		--key->pad_len;
	}

	return CCERR_OK;
}
