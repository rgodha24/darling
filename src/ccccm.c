/* SPDX-License-Identifier: GPL-3.0-only */

// CCM: counter mode with CBC-MAC (NIST SP 800-38C, with the formatting of its appendix A).

#include <corecrypto/ccmode_factory.h>
#include <stdbool.h>

#define CCM_BLOCK_SIZE 16

// the order the calls come in: associated data, then text, then the tag
enum {
	CCM_NO_NONCE = 0,
	CCM_ASSOCIATED_DATA,
	CCM_TEXT,
	CCM_DONE,
};

static ccecb_ctx* ecb_key(ccccm_ctx* ctx) {
	return (ccecb_ctx*)((struct _ccmode_ccm_key*)ctx)->u;
}

static int encrypt_block(ccccm_ctx* ctx, const uint8_t* in, uint8_t* out) {
	return ((struct _ccmode_ccm_key*)ctx)->ecb->ecb(ecb_key(ctx), 1, in, out);
}

int ccmode_ccm_init(const struct ccmode_ccm* ccm, ccccm_ctx* ctx, size_t rawkey_len, const void* rawkey) {
	struct _ccmode_ccm_key* key = (struct _ccmode_ccm_key*)ctx;
	key->ecb = ccm->custom;
	if (key->ecb->block_size != CCM_BLOCK_SIZE)
		return CCERR_PARAMETER;
	return key->ecb->init(key->ecb, ecb_key(ctx), rawkey_len, rawkey);
}

// B_i is the CBC-MAC state; b_i_len bytes of the present block are already in it
static int mac_update(ccccm_ctx* ctx, struct _ccmode_ccm_nonce* state, size_t nbytes, const uint8_t* in) {
	for (size_t i = 0; i < nbytes; ++i) {
		state->B_i[state->b_i_len++] ^= in[i];
		if (state->b_i_len == CCM_BLOCK_SIZE) {
			const int status = encrypt_block(ctx, state->B_i, state->B_i);
			if (status != CCERR_OK)
				return status;
			state->b_i_len = 0;
		}
	}
	return CCERR_OK;
}

// zeros up to the end of the block
static int mac_pad(ccccm_ctx* ctx, struct _ccmode_ccm_nonce* state) {
	if (state->b_i_len == 0)
		return CCERR_OK;
	state->b_i_len = 0;
	return encrypt_block(ctx, state->B_i, state->B_i);
}

static void store_big_endian(uint8_t* out, size_t width, uint64_t value) {
	for (size_t i = width; i > 0; --i) {
		out[i - 1] = (uint8_t)value;
		value >>= 8;
	}
}

int ccmode_ccm_set_iv(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx, size_t nonce_len, const void* nonce, size_t mac_size, size_t auth_len, size_t data_len) {
	struct _ccmode_ccm_nonce* state = (struct _ccmode_ccm_nonce*)nonce_ctx;
	state->mode = CCM_NO_NONCE;

	// SP 800-38C A.1: n is 7 to 13, t is 4 to 16 and even
	if (nonce_len < 7 || nonce_len > 13 || mac_size < 4 || mac_size > 16 || mac_size % 2 != 0)
		return CCERR_PARAMETER;
	// the length of the text has to fit in the q bytes the nonce leaves
	const size_t q = 15 - nonce_len;
	if (q < 8 && (uint64_t)data_len >> (8 * q) != 0)
		return CCERR_PARAMETER;

	cc_zero(sizeof(*state), state);
	state->nonce_size = nonce_len;
	state->mac_size = mac_size;

	// A.2.1: B_0 is the flags, the nonce and the length of the text
	state->B_i[0] = (uint8_t)((auth_len > 0 ? 0x40 : 0) | ((mac_size - 2) / 2) << 3 | (q - 1));
	cc_copy(nonce_len, state->B_i + 1, nonce);
	store_big_endian(state->B_i + 1 + nonce_len, q, data_len);
	int status = encrypt_block(ctx, state->B_i, state->B_i);
	if (status != CCERR_OK)
		return status;

	// A.3: a counter block is the flags, the nonce and the counter; the one with counter 0 encrypts the tag
	state->A_i[0] = (uint8_t)(q - 1);
	cc_copy(nonce_len, state->A_i + 1, nonce);
	status = encrypt_block(ctx, state->A_i, state->MAC);
	if (status != CCERR_OK)
		return status;

	// A.2.2: the length of the associated data goes in front of it
	uint8_t prefix[10];
	size_t prefix_len = 0;
	if (auth_len > 0) {
		if (auth_len < 0xff00) {
			prefix_len = 2;
			store_big_endian(prefix, 2, auth_len);
		} else if ((uint64_t)auth_len <= UINT32_MAX) {
			prefix_len = 6;
			prefix[0] = 0xff;
			prefix[1] = 0xfe;
			store_big_endian(prefix + 2, 4, auth_len);
		} else {
			prefix_len = 10;
			prefix[0] = 0xff;
			prefix[1] = 0xff;
			store_big_endian(prefix + 2, 8, auth_len);
		}
	}

	state->mode = CCM_ASSOCIATED_DATA;
	return mac_update(ctx, state, prefix_len, prefix);
}

int ccmode_ccm_cbcmac(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx, size_t nbytes, const void* in) {
	struct _ccmode_ccm_nonce* state = (struct _ccmode_ccm_nonce*)nonce_ctx;
	if (state->mode != CCM_ASSOCIATED_DATA)
		return CCERR_PARAMETER;
	return mac_update(ctx, state, nbytes, in);
}

static int start_text(ccccm_ctx* ctx, struct _ccmode_ccm_nonce* state) {
	if (state->mode == CCM_TEXT)
		return CCERR_OK;
	if (state->mode != CCM_ASSOCIATED_DATA)
		return CCERR_PARAMETER;
	state->mode = CCM_TEXT;
	return mac_pad(ctx, state);
}

static int ccm_crypt(ccccm_ctx* ctx, struct _ccmode_ccm_nonce* state, size_t nbytes, const uint8_t* in, uint8_t* out, bool encrypt) {
	int status = start_text(ctx, state);
	if (status != CCERR_OK)
		return status;

	for (size_t i = 0; i < nbytes; ++i) {
		if (state->buflen == 0) {
			for (size_t j = CCM_BLOCK_SIZE - 1; j > state->nonce_size; --j)
				if (++state->A_i[j] != 0)
					break;
			if ((status = encrypt_block(ctx, state->A_i, state->buf)) != CCERR_OK)
				return status;
			state->buflen = CCM_BLOCK_SIZE;
		}
		const uint8_t input = in[i];
		const uint8_t output = input ^ state->buf[CCM_BLOCK_SIZE - state->buflen];
		--state->buflen;
		if ((status = mac_update(ctx, state, 1, encrypt ? &input : &output)) != CCERR_OK)
			return status;
		out[i] = output;
	}
	return CCERR_OK;
}

int ccmode_ccm_encrypt(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx, size_t nbytes, const void* in, void* out) {
	return ccm_crypt(ctx, (struct _ccmode_ccm_nonce*)nonce_ctx, nbytes, in, out, true);
}

int ccmode_ccm_decrypt(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx, size_t nbytes, const void* in, void* out) {
	return ccm_crypt(ctx, (struct _ccmode_ccm_nonce*)nonce_ctx, nbytes, in, out, false);
}

// The tag of the text, for the caller to send or to compare with the one received.
int ccmode_ccm_finalize(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx, void* mac) {
	struct _ccmode_ccm_nonce* state = (struct _ccmode_ccm_nonce*)nonce_ctx;
	int status = start_text(ctx, state);
	if (status == CCERR_OK)
		status = mac_pad(ctx, state);
	if (status != CCERR_OK)
		return status;

	cc_xor(state->mac_size, state->MAC, state->MAC, state->B_i);
	cc_copy(state->mac_size, mac, state->MAC);
	state->mode = CCM_DONE;
	return CCERR_OK;
}

int ccmode_ccm_reset(ccccm_ctx* ctx, ccccm_nonce* nonce_ctx) {
	struct _ccmode_ccm_nonce* state = (struct _ccmode_ccm_nonce*)nonce_ctx;
	cc_clear(sizeof(*state), state);
	return CCERR_OK;
}
