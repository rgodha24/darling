/* SPDX-License-Identifier: GPL-3.0-only */

// Blowfish, written from B. Schneier, "Description of a New Variable-Length Key, 64-Bit Block Cipher (Blowfish)", Fast
// Software Encryption 1993. The boxes are looked up by secret bytes, so it is not constant time; the algorithm is defined
// by those tables.

#include <corecrypto/ccblowfish.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/cc_priv.h>
#include <corecrypto/ccmode_factory.h>
#include <stdbool.h>

#include "ccblowfish_tables.h"

#define BLOWFISH_ROUNDS 16

struct blowfish_key {
	uint32_t p[BLOWFISH_ROUNDS + 2];
	uint32_t s[4][256];
};

static uint32_t blowfish_f(const struct blowfish_key* key, uint32_t x) {
	return ((key->s[0][x >> 24] + key->s[1][x >> 16 & 255]) ^ key->s[2][x >> 8 & 255]) + key->s[3][x & 255];
}

static void blowfish_encrypt_words(const struct blowfish_key* key, uint32_t* left, uint32_t* right) {
	uint32_t l = *left, r = *right;
	for (unsigned i = 0; i < BLOWFISH_ROUNDS; i += 2) {
		l ^= key->p[i];
		r ^= blowfish_f(key, l);
		r ^= key->p[i + 1];
		l ^= blowfish_f(key, r);
	}
	*left = r ^ key->p[BLOWFISH_ROUNDS + 1];
	*right = l ^ key->p[BLOWFISH_ROUNDS];
}

static void blowfish_decrypt_words(const struct blowfish_key* key, uint32_t* left, uint32_t* right) {
	uint32_t l = *left, r = *right;
	for (unsigned i = BLOWFISH_ROUNDS; i > 0; i -= 2) {
		l ^= key->p[i + 1];
		r ^= blowfish_f(key, l);
		r ^= key->p[i];
		l ^= blowfish_f(key, r);
	}
	*left = r ^ key->p[0];
	*right = l ^ key->p[1];
}

static int blowfish_init(const struct ccmode_ecb* ecb, ccecb_ctx* ctx, size_t key_len, const void* key) {
	struct blowfish_key* schedule = (struct blowfish_key*)ctx;
	const uint8_t* bytes = key;
	if (key_len < CCBLOWFISH_KEY_SIZE_MIN || key_len > CCBLOWFISH_KEY_SIZE_MAX)
		return CCERR_PARAMETER;

	size_t at = 0;
	for (unsigned i = 0; i < BLOWFISH_ROUNDS + 2; ++i) {
		uint32_t word = 0;
		for (unsigned j = 0; j < 4; ++j) {
			word = word << 8 | bytes[at];
			at = at + 1 == key_len ? 0 : at + 1;
		}
		schedule->p[i] = blowfish_initial_p[i] ^ word;
	}
	cc_copy(sizeof schedule->s, schedule->s, blowfish_initial_s);

	uint32_t left = 0, right = 0;
	for (unsigned i = 0; i < BLOWFISH_ROUNDS + 2; i += 2) {
		blowfish_encrypt_words(schedule, &left, &right);
		schedule->p[i] = left;
		schedule->p[i + 1] = right;
	}
	for (unsigned box = 0; box < 4; ++box) {
		for (unsigned i = 0; i < 256; i += 2) {
			blowfish_encrypt_words(schedule, &left, &right);
			schedule->s[box][i] = left;
			schedule->s[box][i + 1] = right;
		}
	}
	return CCERR_OK;
}

static int blowfish_crypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out,
                          void (*words)(const struct blowfish_key*, uint32_t*, uint32_t*)) {
	const uint8_t* input = in;
	uint8_t* output = out;

	for (size_t block = 0; block < nblocks; ++block) {
		uint32_t left, right;
		CC_LOAD32_BE(left, input);
		CC_LOAD32_BE(right, input + 4);
		words((const struct blowfish_key*)ctx, &left, &right);
		CC_STORE32_BE(left, output);
		CC_STORE32_BE(right, output + 4);
		input += CCBLOWFISH_BLOCK_SIZE;
		output += CCBLOWFISH_BLOCK_SIZE;
	}
	return CCERR_OK;
}

static int blowfish_encrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	return blowfish_crypt(ctx, nblocks, in, out, blowfish_encrypt_words);
}

static int blowfish_decrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	return blowfish_crypt(ctx, nblocks, in, out, blowfish_decrypt_words);
}

const struct ccmode_ecb ccblowfish_ltc_ecb_encrypt_mode = {
	.size = sizeof(struct blowfish_key),
	.block_size = CCBLOWFISH_BLOCK_SIZE,
	.init = blowfish_init,
	.ecb = blowfish_encrypt,
};

const struct ccmode_ecb ccblowfish_ltc_ecb_decrypt_mode = {
	.size = sizeof(struct blowfish_key),
	.block_size = CCBLOWFISH_BLOCK_SIZE,
	.init = blowfish_init,
	.ecb = blowfish_decrypt,
};

const struct ccmode_ecb* ccblowfish_ecb_encrypt_mode() {
	return &ccblowfish_ltc_ecb_encrypt_mode;
}

const struct ccmode_ecb* ccblowfish_ecb_decrypt_mode() {
	return &ccblowfish_ltc_ecb_decrypt_mode;
}

CCMODE_CBC_FACTORY(blowfish, encrypt)
CCMODE_CBC_FACTORY(blowfish, decrypt)
CCMODE_CFB_FACTORY(blowfish, cfb, encrypt)
CCMODE_CFB_FACTORY(blowfish, cfb, decrypt)
CCMODE_CFB_FACTORY(blowfish, cfb8, encrypt)
CCMODE_CFB_FACTORY(blowfish, cfb8, decrypt)
CCMODE_CTR_FACTORY(blowfish)
CCMODE_OFB_FACTORY(blowfish)
