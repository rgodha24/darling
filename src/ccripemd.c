/* SPDX-License-Identifier: GPL-3.0-only */

// RIPEMD-128, -160, -256 and -320, written from H. Dobbertin, A. Bosselaers, B. Preneel, "RIPEMD-160: A Strengthened
// Version of RIPEMD" (1996), and the pseudocode of RIPEMD-256 and -320 the authors published with it.

#include <corecrypto/ccripemd.h>
#include <corecrypto/ccmd4.h>
#include <corecrypto/cc_priv.h>
#include <corecrypto/ccdigest_priv.h>
#include <corecrypto/ccsha1.h>
#include <string.h>

// which message word a step takes, and how far it rotates, on the left and the right line
static const uint8_t left_word[80] = {
	 0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
	 7,  4, 13,  1, 10,  6, 15,  3, 12,  0,  9,  5,  2, 14, 11,  8,
	 3, 10, 14,  4,  9, 15,  8,  1,  2,  7,  0,  6, 13, 11,  5, 12,
	 1,  9, 11, 10,  0,  8, 12,  4, 13,  3,  7, 15, 14,  5,  6,  2,
	 4,  0,  5,  9,  7, 12,  2, 10, 14,  1,  3,  8, 11,  6, 15, 13,
};
static const uint8_t right_word[80] = {
	 5, 14,  7,  0,  9,  2, 11,  4, 13,  6, 15,  8,  1, 10,  3, 12,
	 6, 11,  3,  7,  0, 13,  5, 10, 14, 15,  8, 12,  4,  9,  1,  2,
	15,  5,  1,  3,  7, 14,  6,  9, 11,  8, 12,  2, 10,  0,  4, 13,
	 8,  6,  4,  1,  3, 11, 15,  0,  5, 12,  2, 13,  9,  7, 10, 14,
	12, 15, 10,  4,  1,  5,  8,  7,  6,  2, 13, 14,  0,  3,  9, 11,
};
static const uint8_t left_shift[80] = {
	11, 14, 15, 12,  5,  8,  7,  9, 11, 13, 14, 15,  6,  7,  9,  8,
	 7,  6,  8, 13, 11,  9,  7, 15,  7, 12, 15,  9, 11,  7, 13, 12,
	11, 13,  6,  7, 14,  9, 13, 15, 14,  8, 13,  6,  5, 12,  7,  5,
	11, 12, 14, 15, 14, 15,  9,  8,  9, 14,  5,  6,  8,  6,  5, 12,
	 9, 15,  5, 11,  6,  8, 13, 12,  5, 12, 13, 14, 11,  8,  5,  6,
};
static const uint8_t right_shift[80] = {
	 8,  9,  9, 11, 13, 15, 15,  5,  7,  7,  8, 11, 14, 14, 12,  6,
	 9, 13, 15,  7, 12,  8,  9, 11,  7,  7, 12,  7,  6, 15, 13, 11,
	 9,  7, 15, 11,  8,  6,  6, 14, 12, 13,  5, 14, 13, 13,  7,  5,
	15,  5,  8, 11, 14, 14,  6, 14,  6,  9, 12,  9, 12,  5, 15,  8,
	 8,  5, 12,  9, 12,  5, 14,  6,  8, 13,  6,  5, 15, 13, 11, 11,
};
static const uint32_t left_constant[5] = {0, 0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xa953fd4e};
static const uint32_t right_constant_4[4] = {0x50a28be6, 0x5c4dd124, 0x6d703ef3, 0};
static const uint32_t right_constant_5[5] = {0x50a28be6, 0x5c4dd124, 0x6d703ef3, 0x7a6d76e9, 0};

static uint32_t rotate_left(uint32_t value, unsigned count) {
	return value << count | value >> (32 - count);
}

static uint32_t mix(unsigned function, uint32_t x, uint32_t y, uint32_t z) {
	switch (function) {
		case 0: return x ^ y ^ z;
		case 1: return (x & y) | (~x & z);
		case 2: return (x | ~y) ^ z;
		case 3: return (x & z) | (y & ~z);
		default: return x ^ (y | ~z);
	}
}

// 16 steps of one line. The four word variants have no E and no last rotation.
static void round4(uint32_t* v, const uint32_t* x, const uint8_t* word, const uint8_t* shift, unsigned function, uint32_t constant) {
	for (unsigned i = 0; i < 16; ++i) {
		const uint32_t t = rotate_left(v[0] + mix(function, v[1], v[2], v[3]) + x[word[i]] + constant, shift[i]);
		v[0] = v[3];
		v[3] = v[2];
		v[2] = v[1];
		v[1] = t;
	}
}

static void round5(uint32_t* v, const uint32_t* x, const uint8_t* word, const uint8_t* shift, unsigned function, uint32_t constant) {
	for (unsigned i = 0; i < 16; ++i) {
		const uint32_t t = rotate_left(v[0] + mix(function, v[1], v[2], v[3]) + x[word[i]] + constant, shift[i]) + v[4];
		v[0] = v[4];
		v[4] = v[3];
		v[3] = rotate_left(v[2], 10);
		v[2] = v[1];
		v[1] = t;
	}
}

static void load_block(uint32_t* x, const uint8_t* in) {
	for (unsigned i = 0; i < 16; ++i)
		x[i] = (uint32_t)in[4 * i] | (uint32_t)in[4 * i + 1] << 8 | (uint32_t)in[4 * i + 2] << 16 | (uint32_t)in[4 * i + 3] << 24;
}

static void swap_words(uint32_t* a, uint32_t* b) {
	const uint32_t t = *a;
	*a = *b;
	*b = t;
}

static void rmd128_compress(ccdigest_state_t state, size_t nblocks, const void* in) {
	uint32_t* h = ccdigest_u32(state);
	for (const uint8_t* block = in; nblocks > 0; --nblocks, block += CCRMD_BLOCK_SIZE) {
		uint32_t x[16], l[4], r[4];
		load_block(x, block);
		memcpy(l, h, sizeof l);
		memcpy(r, h, sizeof r);
		for (unsigned j = 0; j < 4; ++j) {
			round4(l, x, left_word + 16 * j, left_shift + 16 * j, j, left_constant[j]);
			round4(r, x, right_word + 16 * j, right_shift + 16 * j, 3 - j, right_constant_4[j]);
		}
		const uint32_t t = h[1] + l[2] + r[3];
		h[1] = h[2] + l[3] + r[0];
		h[2] = h[3] + l[0] + r[1];
		h[3] = h[0] + l[1] + r[2];
		h[0] = t;
	}
}

static void rmd160_compress(ccdigest_state_t state, size_t nblocks, const void* in) {
	uint32_t* h = ccdigest_u32(state);
	for (const uint8_t* block = in; nblocks > 0; --nblocks, block += CCRMD_BLOCK_SIZE) {
		uint32_t x[16], l[5], r[5];
		load_block(x, block);
		memcpy(l, h, sizeof l);
		memcpy(r, h, sizeof r);
		for (unsigned j = 0; j < 5; ++j) {
			round5(l, x, left_word + 16 * j, left_shift + 16 * j, j, left_constant[j]);
			round5(r, x, right_word + 16 * j, right_shift + 16 * j, 4 - j, right_constant_5[j]);
		}
		const uint32_t t = h[1] + l[2] + r[3];
		h[1] = h[2] + l[3] + r[4];
		h[2] = h[3] + l[4] + r[0];
		h[3] = h[4] + l[0] + r[1];
		h[4] = h[0] + l[1] + r[2];
		h[0] = t;
	}
}

// The wide variants keep the two lines apart and swap one word between them after every round.
static void rmd256_compress(ccdigest_state_t state, size_t nblocks, const void* in) {
	uint32_t* h = ccdigest_u32(state);
	for (const uint8_t* block = in; nblocks > 0; --nblocks, block += CCRMD_BLOCK_SIZE) {
		uint32_t x[16], v[8];
		load_block(x, block);
		memcpy(v, h, sizeof v);
		for (unsigned j = 0; j < 4; ++j) {
			round4(v, x, left_word + 16 * j, left_shift + 16 * j, j, left_constant[j]);
			round4(v + 4, x, right_word + 16 * j, right_shift + 16 * j, 3 - j, right_constant_4[j]);
			swap_words(&v[j], &v[4 + j]);
		}
		for (unsigned i = 0; i < 8; ++i)
			h[i] += v[i];
	}
}

static void rmd320_compress(ccdigest_state_t state, size_t nblocks, const void* in) {
	static const uint8_t swapped[5] = {1, 3, 0, 2, 4};
	uint32_t* h = ccdigest_u32(state);
	for (const uint8_t* block = in; nblocks > 0; --nblocks, block += CCRMD_BLOCK_SIZE) {
		uint32_t x[16], v[10];
		load_block(x, block);
		memcpy(v, h, sizeof v);
		for (unsigned j = 0; j < 5; ++j) {
			round5(v, x, left_word + 16 * j, left_shift + 16 * j, j, left_constant[j]);
			round5(v + 5, x, right_word + 16 * j, right_shift + 16 * j, 4 - j, right_constant_5[j]);
			swap_words(&v[swapped[j]], &v[5 + swapped[j]]);
		}
		for (unsigned i = 0; i < 10; ++i)
			h[i] += v[i];
	}
}

static const uint32_t rmd256_initial_state[8] = {
	0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476,
	0x76543210, 0xfedcba98, 0x89abcdef, 0x01234567,
};

static const uint32_t rmd320_initial_state[10] = {
	0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0,
	0x76543210, 0xfedcba98, 0x89abcdef, 0x01234567, 0x3c2d1e0f,
};

const struct ccdigest_info ccrmd128_ltc_di = {
    .output_size = CCRMD128_OUTPUT_SIZE,
    .state_size = CCRMD128_STATE_SIZE,
    .block_size = CCRMD_BLOCK_SIZE,
    .oid_size = 8,
    .oid = CC_DIGEST_OID_RMD128,
    .initial_state = ccmd4_initial_state,
    .compress = rmd128_compress,
    .final = ccdigest_final_64le,
};

const struct ccdigest_info ccrmd160_ltc_di = {
    .output_size = CCRMD160_OUTPUT_SIZE,
    .state_size = CCRMD160_STATE_SIZE,
    .block_size = CCRMD_BLOCK_SIZE,
    .oid_size = 7,
    .oid = CC_DIGEST_OID_RMD160,
    .initial_state = ccsha1_initial_state,
    .compress = rmd160_compress,
    .final = ccdigest_final_64le,
};

const struct ccdigest_info ccrmd256_ltc_di = {
    .output_size = CCRMD256_OUTPUT_SIZE,
    .state_size = CCRMD256_STATE_SIZE,
    .block_size = CCRMD_BLOCK_SIZE,
    .oid_size = 7,
    .oid = CC_DIGEST_OID_RMD256,
    .initial_state = rmd256_initial_state,
    .compress = rmd256_compress,
    .final = ccdigest_final_64le,
};

const struct ccdigest_info ccrmd320_ltc_di = {
    .output_size = CCRMD320_OUTPUT_SIZE,
    .state_size = CCRMD320_STATE_SIZE,
    .block_size = CCRMD_BLOCK_SIZE,
    .oid_size = 0,
    .oid = CC_DIGEST_OID_RMD320,
    .initial_state = rmd320_initial_state,
    .compress = rmd320_compress,
    .final = ccdigest_final_64le,
};
