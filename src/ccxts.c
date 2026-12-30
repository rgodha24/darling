/* SPDX-License-Identifier: GPL-3.0-only */

// XTS over whole blocks (IEEE Std 1619-2007 section 5, NIST SP 800-38E). ccpad.c adds the ciphertext stealing for a last
// block that is not full.

#include <corecrypto/ccmode_factory.h>

#define XTS_BLOCK_SIZE 16

// SP 800-38E section 4: a data unit has at most 2^20 blocks
#define XTS_MAX_BLOCKS ((size_t)1 << 20)

// u holds the key for the data and the key for the tweak
static ccecb_ctx* data_key_ctx(struct _ccmode_xts_key* key) {
	return (ccecb_ctx*)key->u;
}

static ccecb_ctx* tweak_key_ctx(struct _ccmode_xts_key* key) {
	return (ccecb_ctx*)(key->u + ccn_nof_size(key->ecb->size));
}

static int xts_schedule(const struct ccmode_xts* xts, struct _ccmode_xts_key* key, size_t key_nbytes, const void* data_key, const void* tweak_key) {
	key->ecb = xts->custom;
	key->ecb_encrypt = xts->custom1;
	if (key->ecb->block_size != XTS_BLOCK_SIZE)
		return CCERR_PARAMETER;

	const int status = key->ecb->init(key->ecb, data_key_ctx(key), key_nbytes, data_key);
	if (status != CCERR_OK)
		return status;
	return key->ecb_encrypt->init(key->ecb_encrypt, tweak_key_ctx(key), key_nbytes, tweak_key);
}

int ccmode_xts_init(const struct ccmode_xts* xts, ccxts_ctx* ctx, size_t key_nbytes, const void* data_key, const void* tweak_key) {
	// IEEE 1619 has XTS-AES-128 and XTS-AES-256 only
	if (key_nbytes != 16 && key_nbytes != 32)
		return CCERR_PARAMETER;
	// ccmode.h: the two keys must be different
	if (cc_cmp_safe(key_nbytes, data_key, tweak_key) == 0)
		return CCERR_PARAMETER;
	return xts_schedule(xts, (struct _ccmode_xts_key*)ctx, key_nbytes, data_key, tweak_key);
}

void ccmode_xts_key_sched(const struct ccmode_xts* xts, ccxts_ctx* ctx, size_t key_nbytes, const void* data_key, const void* tweak_key) {
	xts_schedule(xts, (struct _ccmode_xts_key*)ctx, key_nbytes, data_key, tweak_key);
}

int ccmode_xts_set_tweak(const ccxts_ctx* ctx, ccxts_tweak* tweak, const void* iv) {
	struct _ccmode_xts_key* key = (struct _ccmode_xts_key*)ctx;
	struct _ccmode_xts_tweak* state = (struct _ccmode_xts_tweak*)tweak;

	state->blocks_processed = 0;
	return key->ecb_encrypt->ecb(tweak_key_ctx(key), 1, iv, state->u);
}

// times alpha in GF(2^128), little-endian, without a branch on the tweak
static void next_tweak(uint8_t* tweak) {
	uint8_t carry = 0;
	for (size_t i = 0; i < XTS_BLOCK_SIZE; ++i) {
		const uint8_t out = tweak[i] >> 7;
		tweak[i] = (uint8_t)(tweak[i] << 1) | carry;
		carry = out;
	}
	tweak[0] ^= (uint8_t)(0 - carry) & 0x87;
}

void* ccmode_xts_crypt(const ccxts_ctx* ctx, ccxts_tweak* tweak, size_t nblocks, const void* in, void* out) {
	struct _ccmode_xts_key* key = (struct _ccmode_xts_key*)ctx;
	struct _ccmode_xts_tweak* state = (struct _ccmode_xts_tweak*)tweak;
	uint8_t* const t = (uint8_t*)state->u;
	const uint8_t* input = in;
	uint8_t* output = out;

	if (nblocks > XTS_MAX_BLOCKS - state->blocks_processed)
		return NULL;
	state->blocks_processed += nblocks;

	for (size_t i = 0; i < nblocks; ++i) {
		uint8_t block[XTS_BLOCK_SIZE];
		cc_xor(XTS_BLOCK_SIZE, block, input, t);
		if (key->ecb->ecb(data_key_ctx(key), 1, block, block) != CCERR_OK)
			return NULL;
		cc_xor(XTS_BLOCK_SIZE, output, block, t);
		next_tweak(t);
		input += XTS_BLOCK_SIZE;
		output += XTS_BLOCK_SIZE;
	}

	return t;
}
