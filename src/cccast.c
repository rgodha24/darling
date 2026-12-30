/* SPDX-License-Identifier: GPL-3.0-only */

// CAST-128, written from RFC 2144. The boxes are looked up by secret bytes, so it is not constant time; the algorithm is
// defined by those tables.

#include <corecrypto/cccast.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/cc_priv.h>
#include <corecrypto/ccmode_factory.h>
#include <stdbool.h>

#include "cccast_tables.h"

struct cast_key {
	uint32_t mask[16];
	uint8_t rotate[16];
	uint32_t rounds;
};

static uint32_t rotate_left(uint32_t value, unsigned count) {
	return value << (count & 31) | value >> (-count & 31);
}

// S5[a] ^ S6[b] ^ S7[c] ^ S8[d] ^ S(5 + extra)[e], the shape of every line of section 2.4
static uint32_t schedule_mix(const uint8_t* k, unsigned a, unsigned b, unsigned c, unsigned d, unsigned extra, uint8_t e) {
	return cast_s[4][k[a]] ^ cast_s[5][k[b]] ^ cast_s[6][k[c]] ^ cast_s[7][k[d]] ^ cast_s[4 + extra][e];
}

static uint32_t load(const uint8_t* in) {
	uint32_t value;
	CC_LOAD32_BE(value, in);
	return value;
}

static void store(uint8_t* out, uint32_t value) {
	CC_STORE32_BE(value, out);
}

// section 2.4: 16 subkeys, leaving x ready for the next 16
static void schedule_half(uint8_t* x, uint32_t* k) {
	uint8_t z[16];

	for (unsigned part = 0; part < 2; ++part) {
		store(z, load(x) ^ schedule_mix(x, 0xd, 0xf, 0xc, 0xe, 2, x[0x8]));
		store(z + 4, load(x + 8) ^ schedule_mix(z, 0x0, 0x2, 0x1, 0x3, 3, x[0xa]));
		store(z + 8, load(x + 12) ^ schedule_mix(z, 0x7, 0x6, 0x5, 0x4, 0, x[0x9]));
		store(z + 12, load(x + 4) ^ schedule_mix(z, 0xa, 0x9, 0xb, 0x8, 1, x[0xb]));
		if (part == 0) {
			*k++ = schedule_mix(z, 0x8, 0x9, 0x7, 0x6, 0, z[0x2]);
			*k++ = schedule_mix(z, 0xa, 0xb, 0x5, 0x4, 1, z[0x6]);
			*k++ = schedule_mix(z, 0xc, 0xd, 0x3, 0x2, 2, z[0x9]);
			*k++ = schedule_mix(z, 0xe, 0xf, 0x1, 0x0, 3, z[0xc]);
		} else {
			*k++ = schedule_mix(z, 0x3, 0x2, 0xc, 0xd, 0, z[0x9]);
			*k++ = schedule_mix(z, 0x1, 0x0, 0xe, 0xf, 1, z[0xc]);
			*k++ = schedule_mix(z, 0x7, 0x6, 0x8, 0x9, 2, z[0x2]);
			*k++ = schedule_mix(z, 0x5, 0x4, 0xa, 0xb, 3, z[0x6]);
		}

		store(x, load(z + 8) ^ schedule_mix(z, 0x5, 0x7, 0x4, 0x6, 2, z[0x0]));
		store(x + 4, load(z) ^ schedule_mix(x, 0x0, 0x2, 0x1, 0x3, 3, z[0x2]));
		store(x + 8, load(z + 4) ^ schedule_mix(x, 0x7, 0x6, 0x5, 0x4, 0, z[0x1]));
		store(x + 12, load(z + 12) ^ schedule_mix(x, 0xa, 0x9, 0xb, 0x8, 1, z[0x3]));
		if (part == 0) {
			*k++ = schedule_mix(x, 0x3, 0x2, 0xc, 0xd, 0, x[0x8]);
			*k++ = schedule_mix(x, 0x1, 0x0, 0xe, 0xf, 1, x[0xd]);
			*k++ = schedule_mix(x, 0x7, 0x6, 0x8, 0x9, 2, x[0x3]);
			*k++ = schedule_mix(x, 0x5, 0x4, 0xa, 0xb, 3, x[0x7]);
		} else {
			*k++ = schedule_mix(x, 0x8, 0x9, 0x7, 0x6, 0, x[0x3]);
			*k++ = schedule_mix(x, 0xa, 0xb, 0x5, 0x4, 1, x[0x7]);
			*k++ = schedule_mix(x, 0xc, 0xd, 0x3, 0x2, 2, x[0x8]);
			*k++ = schedule_mix(x, 0xe, 0xf, 0x1, 0x0, 3, x[0xd]);
		}
	}
	cc_clear(sizeof z, z);
}

static int cast_init(const struct ccmode_ecb* ecb, ccecb_ctx* ctx, size_t key_len, const void* key) {
	struct cast_key* schedule = (struct cast_key*)ctx;
	if (key_len < CCCAST_MIN_KEY_LENGTH || key_len > CCCAST_KEY_LENGTH)
		return CCERR_PARAMETER;

	// section 2.5: a shorter key ends in zeros, and with up to 80 bits there are 12 rounds
	uint8_t x[16] = {0};
	cc_copy(key_len, x, key);
	schedule->rounds = key_len <= 10 ? 12 : 16;

	uint32_t subkeys[32];
	schedule_half(x, subkeys);
	schedule_half(x, subkeys + 16);
	for (unsigned i = 0; i < 16; ++i) {
		schedule->mask[i] = subkeys[i];
		schedule->rotate[i] = subkeys[16 + i] & 31;
	}
	cc_clear(sizeof x, x);
	cc_clear(sizeof subkeys, subkeys);
	return CCERR_OK;
}

// section 2.2: the three functions take turns
static uint32_t cast_round(const struct cast_key* key, unsigned round, uint32_t data) {
	uint32_t i, value;
	switch (round % 3) {
		case 0:
			i = rotate_left(key->mask[round] + data, key->rotate[round]);
			value = ((cast_s[0][i >> 24] ^ cast_s[1][i >> 16 & 255]) - cast_s[2][i >> 8 & 255]) + cast_s[3][i & 255];
			break;
		case 1:
			i = rotate_left(key->mask[round] ^ data, key->rotate[round]);
			value = ((cast_s[0][i >> 24] - cast_s[1][i >> 16 & 255]) + cast_s[2][i >> 8 & 255]) ^ cast_s[3][i & 255];
			break;
		default:
			i = rotate_left(key->mask[round] - data, key->rotate[round]);
			value = ((cast_s[0][i >> 24] + cast_s[1][i >> 16 & 255]) ^ cast_s[2][i >> 8 & 255]) - cast_s[3][i & 255];
			break;
	}
	return value;
}

static int cast_crypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out, bool encrypt) {
	const struct cast_key* key = (const struct cast_key*)ctx;
	const uint8_t* input = in;
	uint8_t* output = out;

	for (size_t block = 0; block < nblocks; ++block) {
		uint32_t left = load(input), right = load(input + 4);
		for (unsigned i = 0; i < key->rounds; ++i) {
			const uint32_t next = left ^ cast_round(key, encrypt ? i : key->rounds - 1 - i, right);
			left = right;
			right = next;
		}
		store(output, right);
		store(output + 4, left);
		input += CCCAST_BLOCK_SIZE;
		output += CCCAST_BLOCK_SIZE;
	}
	return CCERR_OK;
}

static int cast_encrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	return cast_crypt(ctx, nblocks, in, out, true);
}

static int cast_decrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	return cast_crypt(ctx, nblocks, in, out, false);
}

const struct ccmode_ecb cccast_eay_ecb_encrypt_mode = {
	.size = sizeof(struct cast_key),
	.block_size = CCCAST_BLOCK_SIZE,
	.init = cast_init,
	.ecb = cast_encrypt,
};

const struct ccmode_ecb cccast_eay_ecb_decrypt_mode = {
	.size = sizeof(struct cast_key),
	.block_size = CCCAST_BLOCK_SIZE,
	.init = cast_init,
	.ecb = cast_decrypt,
};

const struct ccmode_ecb* cccast_ecb_encrypt_mode() {
	return &cccast_eay_ecb_encrypt_mode;
}

const struct ccmode_ecb* cccast_ecb_decrypt_mode() {
	return &cccast_eay_ecb_decrypt_mode;
}

CCMODE_CBC_FACTORY(cast, encrypt)
CCMODE_CBC_FACTORY(cast, decrypt)
CCMODE_CFB_FACTORY(cast, cfb, encrypt)
CCMODE_CFB_FACTORY(cast, cfb, decrypt)
CCMODE_CFB_FACTORY(cast, cfb8, encrypt)
CCMODE_CFB_FACTORY(cast, cfb8, decrypt)
CCMODE_CTR_FACTORY(cast)
CCMODE_OFB_FACTORY(cast)
