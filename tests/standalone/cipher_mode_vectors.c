/* SPDX-License-Identifier: GPL-3.0-only */

// Known answers for the cipher modes, CMAC, the legacy ciphers, RIPEMD and two key derivation functions, in both
// directions, in place, and with the data in pieces.

#include <corecrypto/ccaes.h>
#include <corecrypto/ccansikdf.h>
#include <corecrypto/ccblowfish.h>
#include <corecrypto/cccast.h>
#include <corecrypto/cccmac.h>
#include <corecrypto/ccnistkdf.h>
#include <corecrypto/ccpad.h>
#include <corecrypto/ccrc2.h>
#include <corecrypto/ccripemd.h>
#include <corecrypto/ccsha2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum kind {
	CFB, CFB8, OFB, CAST_CBC, CAST_CFB, CAST_OFB, BLOWFISH_CBC, BLOWFISH_CFB, BLOWFISH_OFB, RC2_CBC, XTS, CCM, CCM_LONG_AAD,
	CMAC, CTS1, CTS2, CTS3, KBKDF_CTR, X963, RMD128, RMD160, RMD256, RMD320,
};

struct vector {
	enum kind kind;
	const char *name, *key, *iv, *extra, *plain, *cipher;
};

#include "cipher_mode_vectors.h"

struct bytes {
	size_t len;
	uint8_t data[128];
};

static struct bytes unhex(const char* text) {
	struct bytes b = {strlen(text) / 2};
	for (size_t i = 0; i < b.len; ++i)
		sscanf(text + 2 * i, "%2hhx", &b.data[i]);
	return b;
}

// the sizes of the pieces: 1, 2, 3, ... bytes
#define PIECES(total, size, at) \
	for (size_t at = 0, size = 1; at < (total) && ((size = size > (total) - at ? (total) - at : size), 1); at += size, ++size)

static int run_cfb(const struct ccmode_cfb* m, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	cccfb_ctx_decl(m->size, ctx);
	int status = m->init(m, ctx, k->len, k->data, iv->data);
	PIECES(len, size, at) status |= m->cfb(ctx, size, text + at, text + at);
	return status;
}

static int run_cfb8(const struct ccmode_cfb8* m, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	cccfb8_ctx_decl(m->size, ctx);
	int status = m->init(m, ctx, k->len, k->data, iv->data);
	PIECES(len, size, at) status |= m->cfb8(ctx, size, text + at, text + at);
	return status;
}

static int run_ofb(const struct ccmode_ofb* m, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	ccofb_ctx_decl(m->size, ctx);
	int status = m->init(m, ctx, k->len, k->data, iv->data);
	PIECES(len, size, at) status |= m->ofb(ctx, size, text + at, text + at);
	return status;
}

static int run_cbc(const struct ccmode_cbc* m, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	return cccbc_one_shot(m, k->len, k->data, iv->data, len / m->block_size, text, text);
}

static int run_cts(const struct vector* v, int encrypt, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	static size_t (*const functions[3][2])(const struct ccmode_cbc*, cccbc_ctx*, cccbc_iv*, size_t, const void*, void*) = {
		{ccpad_cts1_decrypt, ccpad_cts1_encrypt}, {ccpad_cts2_decrypt, ccpad_cts2_encrypt}, {ccpad_cts3_decrypt, ccpad_cts3_encrypt},
	};
	const struct ccmode_cbc* m = encrypt ? ccaes_cbc_encrypt_mode() : ccaes_cbc_decrypt_mode();
	cccbc_ctx_decl(m->size, ctx);
	cccbc_iv_decl(m->block_size, chain);
	const int status = cccbc_init(m, ctx, k->len, k->data);
	cccbc_set_iv(m, chain, iv->data);
	return status || functions[v->kind - CTS1][encrypt](m, ctx, chain, len, text, text) != len;
}

static int run_xts(int encrypt, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len) {
	const struct ccmode_xts* m = encrypt ? ccaes_xts_encrypt_mode() : ccaes_xts_decrypt_mode();
	ccxts_ctx_decl(m->size, ctx);
	ccxts_tweak_decl(m->tweak_size, tweak);
	int status = ccxts_init(m, ctx, k->len / 2, k->data, k->data + k->len / 2);
	status |= ccxts_set_tweak(m, ctx, tweak, iv->data);
	if (encrypt)
		ccpad_xts_encrypt(m, ctx, tweak, len, text, text);
	else
		status |= ccpad_xts_decrypt(m, ctx, tweak, len, text, text) != len;
	return status;
}

static int run_ccm(const struct vector* v, int encrypt, const struct bytes* k, const struct bytes* iv, uint8_t* text, size_t len,
                   uint8_t* tag, size_t tag_len) {
	const struct ccmode_ccm* m = encrypt ? ccaes_ccm_encrypt_mode() : ccaes_ccm_decrypt_mode();
	ccccm_ctx_decl(m->size, ctx);
	ccccm_nonce_decl(m->nonce_size, nonce);
	const struct bytes extra = unhex(v->extra);
	size_t aad_len = v->kind == CCM_LONG_AAD ? 65536 : extra.len;
	uint8_t* aad = malloc(aad_len + 1);
	for (size_t i = 0; i < aad_len; ++i)
		aad[i] = v->kind == CCM_LONG_AAD ? (uint8_t)i : extra.data[i];

	int status = ccccm_init(m, ctx, k->len, k->data);
	status |= ccccm_set_iv(m, ctx, nonce, iv->len, iv->data, tag_len, aad_len, len);
	PIECES(aad_len, size, at) status |= ccccm_cbcmac(m, ctx, nonce, size, aad + at);
	PIECES(len, size, at) status |= ccccm_update(m, ctx, nonce, size, text + at, text + at);
	status |= ccccm_finalize(m, ctx, nonce, tag);
	free(aad);
	return status;
}

static int check(const struct vector* v, int encrypt) {
	const struct bytes key = unhex(v->key), iv = unhex(v->iv), extra = unhex(v->extra), plain = unhex(v->plain), cipher = unhex(v->cipher);
	const struct bytes *from = encrypt ? &plain : &cipher, *to = encrypt ? &cipher : &plain;
	uint8_t text[128] = {0}, tag[16];
	const size_t len = plain.len;
	memcpy(text, from->data, len);

#define MODE(cipher, mode) (encrypt ? cc##cipher##_##mode##_encrypt_mode() : cc##cipher##_##mode##_decrypt_mode())
	switch (v->kind) {
		case CFB: return run_cfb(MODE(aes, cfb), &key, &iv, text, len) || memcmp(text, to->data, len);
		case CFB8: return run_cfb8(MODE(aes, cfb8), &key, &iv, text, len) || memcmp(text, to->data, len);
		case OFB: return run_ofb(ccaes_ofb_crypt_mode(), &key, &iv, text, len) || memcmp(text, to->data, len);
		case CAST_CBC: return run_cbc(MODE(cast, cbc), &key, &iv, text, len) || memcmp(text, to->data, len);
		case CAST_CFB: return run_cfb(MODE(cast, cfb), &key, &iv, text, len) || memcmp(text, to->data, len);
		case CAST_OFB: return run_ofb(cccast_ofb_crypt_mode(), &key, &iv, text, len) || memcmp(text, to->data, len);
		case BLOWFISH_CBC: return run_cbc(MODE(blowfish, cbc), &key, &iv, text, len) || memcmp(text, to->data, len);
		case BLOWFISH_CFB: return run_cfb(MODE(blowfish, cfb), &key, &iv, text, len) || memcmp(text, to->data, len);
		case BLOWFISH_OFB: return run_ofb(ccblowfish_ofb_crypt_mode(), &key, &iv, text, len) || memcmp(text, to->data, len);
		case RC2_CBC: return run_cbc(MODE(rc2, cbc), &key, &iv, text, len) || memcmp(text, to->data, len);
		case XTS: return run_xts(encrypt, &key, &iv, text, len) || memcmp(text, to->data, len);
		case CTS1: case CTS2: case CTS3: return run_cts(v, encrypt, &key, &iv, text, len) || memcmp(text, to->data, len);
		case CCM: case CCM_LONG_AAD: {
			const size_t tag_len = cipher.len - plain.len;
			return run_ccm(v, encrypt, &key, &iv, text, len, tag, tag_len) || memcmp(text, to->data, len) || memcmp(tag, cipher.data + len, tag_len);
		}
		case CMAC: {
			const struct ccmode_cbc* m = ccaes_cbc_encrypt_mode();
			cccmac_mode_decl(m, ctx);
			if (cccmac_init(m, ctx, (int)key.len, key.data))
				return 1;
			PIECES(len, size, at) cccmac_update(ctx, size, plain.data + at);
			cccmac_final_generate(ctx, sizeof tag, tag);
			return memcmp(tag, cipher.data, sizeof tag);
		}
		case KBKDF_CTR:
			return ccnistkdf_ctr_hmac(ccsha256_di(), key.len, key.data, iv.len, iv.data, extra.len, extra.data, cipher.len, text) || memcmp(text, cipher.data, cipher.len);
		case X963:
			return ccansikdf_x963(ccsha256_di(), key.len, key.data, extra.len, extra.data, cipher.len, text) || memcmp(text, cipher.data, cipher.len);
		case RMD128: case RMD160: case RMD256: case RMD320: {
			static const struct ccdigest_info* const di[] = {&ccrmd128_di, &ccrmd160_di, &ccrmd256_di, &ccrmd320_di};
			ccdigest(di[v->kind - RMD128], len, plain.data, text);
			return memcmp(text, cipher.data, cipher.len);
		}
	}
	return 1;
}

int main(void) {
	int failed = 0, count = 0;
	for (size_t i = 0; i < sizeof vectors / sizeof vectors[0]; ++i) {
		for (int encrypt = 0; encrypt < 2; ++encrypt, ++count) {
			if (check(&vectors[i], encrypt)) {
				printf("FAIL vector %zu (%s) %s\n", i, vectors[i].name, encrypt ? "encrypt" : "decrypt");
				++failed;
			}
		}
	}

	// what cannot be right is refused
	uint8_t key[64] = {0}, iv[16] = {0};
	const struct ccmode_xts* xts = ccaes_xts_encrypt_mode();
	ccxts_ctx_decl(xts->size, xts_ctx);
	if (ccxts_init(xts, xts_ctx, 16, key, key + 16) == 0)
		++failed, puts("FAIL XTS takes two equal keys");
	const struct ccmode_ccm* ccm = ccaes_ccm_encrypt_mode();
	ccccm_ctx_decl(ccm->size, ccm_ctx);
	ccccm_nonce_decl(ccm->nonce_size, nonce);
	ccccm_init(ccm, ccm_ctx, 16, key);
	if (ccccm_set_iv(ccm, ccm_ctx, nonce, 14, iv, 16, 0, 0) == 0 || ccccm_set_iv(ccm, ccm_ctx, nonce, 13, iv, 5, 0, 0) == 0 ||
	    ccccm_set_iv(ccm, ccm_ctx, nonce, 13, iv, 16, 0, 65536) == 0)
		++failed, puts("FAIL CCM takes a nonce, tag or text length it cannot use");

	printf("%s: %d vectors, %d failures\n", failed ? "FAIL" : "ok", count, failed);
	return failed != 0;
}
