/* SPDX-License-Identifier: GPL-3.0-only */

// RC2, written from RFC 2268. The effective key length is the length of the key. The table is looked up by secret bytes, so
// it is not constant time; the algorithm is defined by it.

#include <corecrypto/ccrc2.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/cc_priv.h>
#include <corecrypto/ccmode_factory.h>

struct rc2_key {
	uint16_t k[64];
};

// section 2, PITABLE
static const uint8_t pi_table[256] = {
	0xd9, 0x78, 0xf9, 0xc4, 0x19, 0xdd, 0xb5, 0xed, 0x28, 0xe9, 0xfd, 0x79, 0x4a, 0xa0, 0xd8, 0x9d,
	0xc6, 0x7e, 0x37, 0x83, 0x2b, 0x76, 0x53, 0x8e, 0x62, 0x4c, 0x64, 0x88, 0x44, 0x8b, 0xfb, 0xa2,
	0x17, 0x9a, 0x59, 0xf5, 0x87, 0xb3, 0x4f, 0x13, 0x61, 0x45, 0x6d, 0x8d, 0x09, 0x81, 0x7d, 0x32,
	0xbd, 0x8f, 0x40, 0xeb, 0x86, 0xb7, 0x7b, 0x0b, 0xf0, 0x95, 0x21, 0x22, 0x5c, 0x6b, 0x4e, 0x82,
	0x54, 0xd6, 0x65, 0x93, 0xce, 0x60, 0xb2, 0x1c, 0x73, 0x56, 0xc0, 0x14, 0xa7, 0x8c, 0xf1, 0xdc,
	0x12, 0x75, 0xca, 0x1f, 0x3b, 0xbe, 0xe4, 0xd1, 0x42, 0x3d, 0xd4, 0x30, 0xa3, 0x3c, 0xb6, 0x26,
	0x6f, 0xbf, 0x0e, 0xda, 0x46, 0x69, 0x07, 0x57, 0x27, 0xf2, 0x1d, 0x9b, 0xbc, 0x94, 0x43, 0x03,
	0xf8, 0x11, 0xc7, 0xf6, 0x90, 0xef, 0x3e, 0xe7, 0x06, 0xc3, 0xd5, 0x2f, 0xc8, 0x66, 0x1e, 0xd7,
	0x08, 0xe8, 0xea, 0xde, 0x80, 0x52, 0xee, 0xf7, 0x84, 0xaa, 0x72, 0xac, 0x35, 0x4d, 0x6a, 0x2a,
	0x96, 0x1a, 0xd2, 0x71, 0x5a, 0x15, 0x49, 0x74, 0x4b, 0x9f, 0xd0, 0x5e, 0x04, 0x18, 0xa4, 0xec,
	0xc2, 0xe0, 0x41, 0x6e, 0x0f, 0x51, 0xcb, 0xcc, 0x24, 0x91, 0xaf, 0x50, 0xa1, 0xf4, 0x70, 0x39,
	0x99, 0x7c, 0x3a, 0x85, 0x23, 0xb8, 0xb4, 0x7a, 0xfc, 0x02, 0x36, 0x5b, 0x25, 0x55, 0x97, 0x31,
	0x2d, 0x5d, 0xfa, 0x98, 0xe3, 0x8a, 0x92, 0xae, 0x05, 0xdf, 0x29, 0x10, 0x67, 0x6c, 0xba, 0xc9,
	0xd3, 0x00, 0xe6, 0xcf, 0xe1, 0x9e, 0xa8, 0x2c, 0x63, 0x16, 0x01, 0x3f, 0x58, 0xe2, 0x89, 0xa9,
	0x0d, 0x38, 0x34, 0x1b, 0xab, 0x33, 0xff, 0xb0, 0xbb, 0x48, 0x0c, 0x5f, 0xb9, 0xb1, 0xcd, 0x2e,
	0xc5, 0xf3, 0xdb, 0x47, 0xe5, 0xa5, 0x9c, 0x77, 0x0a, 0xa6, 0x20, 0x68, 0xfe, 0x7f, 0xc1, 0xad,
};

static int rc2_init(const struct ccmode_ecb* ecb, ccecb_ctx* ctx, size_t key_len, const void* key) {
	struct rc2_key* schedule = (struct rc2_key*)ctx;
	if (key_len < 1 || key_len > 128)
		return CCERR_PARAMETER;

	uint8_t l[128];
	cc_copy(key_len, l, key);
	for (size_t i = key_len; i < 128; ++i)
		l[i] = pi_table[(uint8_t)(l[i - 1] + l[i - key_len])];

	// T8 is the length of the key in bytes and TM is 255
	l[128 - key_len] = pi_table[l[128 - key_len]];
	for (size_t i = 128 - key_len; i > 0; --i)
		l[i - 1] = pi_table[l[i] ^ l[i - 1 + key_len]];

	for (unsigned i = 0; i < 64; ++i)
		schedule->k[i] = (uint16_t)(l[2 * i] | l[2 * i + 1] << 8);
	cc_clear(sizeof l, l);
	return CCERR_OK;
}

static const uint8_t rc2_shift[4] = {1, 2, 3, 5};

static uint16_t rotate_left(uint16_t value, unsigned count) {
	return (uint16_t)(value << count | value >> (16 - count));
}

// what the mixing of r[i] adds, apart from the key
static uint16_t choose(const uint16_t* r, unsigned i) {
	const uint16_t before = r[(i + 3) % 4];
	return (uint16_t)((before & r[(i + 2) % 4]) + (~before & r[(i + 1) % 4]));
}

static void load_words(uint16_t* r, const uint8_t* in) {
	for (unsigned i = 0; i < 4; ++i)
		r[i] = (uint16_t)(in[2 * i] | in[2 * i + 1] << 8);
}

static void store_words(uint8_t* out, const uint16_t* r) {
	for (unsigned i = 0; i < 4; ++i) {
		out[2 * i] = (uint8_t)r[i];
		out[2 * i + 1] = (uint8_t)(r[i] >> 8);
	}
}

// section 3: 16 mixing rounds, with a mashing round after the 5th and the 11th
static int rc2_encrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	const uint16_t* k = ((const struct rc2_key*)ctx)->k;

	for (size_t block = 0; block < nblocks; ++block) {
		uint16_t r[4];
		load_words(r, (const uint8_t*)in + block * CCRC2_BLOCK_SIZE);
		for (unsigned round = 0; round < 16; ++round) {
			if (round == 5 || round == 11)
				for (unsigned i = 0; i < 4; ++i)
					r[i] += k[r[(i + 3) % 4] & 63];
			for (unsigned i = 0; i < 4; ++i)
				r[i] = rotate_left((uint16_t)(r[i] + k[4 * round + i] + choose(r, i)), rc2_shift[i]);
		}
		store_words((uint8_t*)out + block * CCRC2_BLOCK_SIZE, r);
	}
	return CCERR_OK;
}

// section 4: the same steps undone in the opposite order
static int rc2_decrypt(const ccecb_ctx* ctx, size_t nblocks, const void* in, void* out) {
	const uint16_t* k = ((const struct rc2_key*)ctx)->k;

	for (size_t block = 0; block < nblocks; ++block) {
		uint16_t r[4];
		load_words(r, (const uint8_t*)in + block * CCRC2_BLOCK_SIZE);
		for (unsigned round = 16; round-- > 0;) {
			for (unsigned i = 4; i-- > 0;)
				r[i] = (uint16_t)(rotate_left(r[i], 16 - rc2_shift[i]) - k[4 * round + i] - choose(r, i));
			if (round == 5 || round == 11)
				for (unsigned i = 4; i-- > 0;)
					r[i] -= k[r[(i + 3) % 4] & 63];
		}
		store_words((uint8_t*)out + block * CCRC2_BLOCK_SIZE, r);
	}
	return CCERR_OK;
}

const struct ccmode_ecb ccrc2_ltc_ecb_encrypt_mode = {
	.size = sizeof(struct rc2_key),
	.block_size = CCRC2_BLOCK_SIZE,
	.init = rc2_init,
	.ecb = rc2_encrypt,
};

const struct ccmode_ecb ccrc2_ltc_ecb_decrypt_mode = {
	.size = sizeof(struct rc2_key),
	.block_size = CCRC2_BLOCK_SIZE,
	.init = rc2_init,
	.ecb = rc2_decrypt,
};

const struct ccmode_ecb* ccrc2_ecb_encrypt_mode() {
	return &ccrc2_ltc_ecb_encrypt_mode;
}

const struct ccmode_ecb* ccrc2_ecb_decrypt_mode() {
	return &ccrc2_ltc_ecb_decrypt_mode;
}

CCMODE_CBC_FACTORY(rc2, encrypt)
CCMODE_CBC_FACTORY(rc2, decrypt)
CCMODE_CFB_FACTORY(rc2, cfb, encrypt)
CCMODE_CFB_FACTORY(rc2, cfb, decrypt)
CCMODE_CFB_FACTORY(rc2, cfb8, encrypt)
CCMODE_CFB_FACTORY(rc2, cfb8, decrypt)
CCMODE_CTR_FACTORY(rc2)
CCMODE_OFB_FACTORY(rc2)
