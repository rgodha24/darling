/* SPDX-License-Identifier: GPL-3.0-only */

// Keys of the NIST curves in the forms they are stored in, ECDH, ECDSA, ECIES, blinding, X25519, RSA key recovery, the
// number theory of ccz, DH parameters and the DES helpers.

#include <corecrypto/ccaes.h>
#include <corecrypto/ccder.h>
#include <corecrypto/ccdes.h>
#include <corecrypto/ccdh.h>
#include <corecrypto/ccec.h>
#include <corecrypto/ccec25519.h>
#include <corecrypto/ccecies.h>
#include <corecrypto/ccmd2.h>
#include <corecrypto/ccrng.h>
#include <corecrypto/ccrsa.h>
#include <corecrypto/ccrsa_priv.h>
#include <corecrypto/ccsha2.h>
#include <corecrypto/ccz.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "key_functions.h"

static int failures, checks;

#define CHECK(condition) \
	do { \
		++checks; \
		if (!(condition)) { \
			printf("FAIL line %d: %s\n", __LINE__, #condition); \
			++failures; \
		} \
	} while (0)

struct bytes {
	size_t len;
	uint8_t data[512];
};

static struct bytes unhex(const char* text) {
	struct bytes b = {strlen(text) / 2};
	for (size_t i = 0; i < b.len; ++i)
		sscanf(text + 2 * i, "%2hhx", &b.data[i]);
	return b;
}

static int same(const uint8_t* a, const struct bytes* b) {
	return memcmp(a, b->data, b->len) == 0;
}

static void test_ec(const struct ec_vector* v, struct ccrng_state* rng) {
	const ccec_const_cp_t cp = ccec_get_cp(v->bits);
	const struct bytes d = unhex(v->private_key), q = unhex(v->public_key), peer = unhex(v->peer), shared = unhex(v->shared), der = unhex(v->der);
	const size_t size = (v->bits + 7) / 8;
	uint8_t x963[1 + 3 * 66], out[512];
	ccec_full_ctx_decl_cp(cp, key);
	ccec_full_ctx_decl_cp(cp, other);

	// X9.63: 04 | x | y | k
	memcpy(x963, q.data, q.len);
	memcpy(x963 + q.len, d.data, d.len);
	CHECK(ccec_x963_import_priv(cp, 1 + 3 * size, x963, key) == 0);
	ccec_x963_export(1, out, key);
	CHECK(memcmp(out, x963, 1 + 3 * size) == 0);
	ccec_x963_export(0, out, key);
	CHECK(same(out, &q));
	x963[3 * size] ^= 1;
	CHECK(ccec_x963_import_priv(cp, 1 + 3 * size, x963, other) != 0);

	// RFC 5915
	const uint8_t *priv, *pub;
	size_t priv_size, pub_size;
	uint64_t version;
	ccoid_t oid;
	CHECK(ccder_decode_eckey(&version, &priv_size, &priv, &oid, &pub_size, &pub, der.data, der.data + der.len) == der.data + der.len);
	CHECK(ccder_encode_eckey_size(priv_size, oid, pub_size) == der.len);
	CHECK(ccder_encode_eckey(priv_size, priv, oid, pub_size, pub, out, out + der.len) == out && same(out, &der));
	CHECK(ccec_der_import_priv(cp, der.len, der.data, other) == 0);

	// the parts
	uint8_t x[66], y[66], k[66];
	size_t bits, x_size = sizeof x, y_size = sizeof y, k_size = sizeof k;
	CHECK(ccec_get_fullkey_components(key, &bits, x, &x_size, y, &y_size, k, &k_size) == 0);
	CHECK(bits == v->bits && x_size == size && y_size == size && k_size == size && memcmp(x, q.data + 1, size) == 0 && memcmp(k, d.data, size) == 0);
	CHECK(ccec_make_priv(bits, x_size, x, y_size, y, k_size, k, other) == 0);
	CHECK(ccec_make_pub(bits, x_size, x, y_size, y, ccec_ctx_pub(other)) == 0);
	y[size - 1] ^= 1;
	CHECK(ccec_make_pub(bits, x_size, x, y_size, y, ccec_ctx_pub(other)) != 0);

	// ECDH
	ccec_pub_ctx_decl_cp(cp, peer_key);
	size_t out_size = sizeof out;
	CHECK(ccec_import_pub(cp, peer.len, peer.data, peer_key) == 0);
	CHECK(ccec_compute_key(key, peer_key, &out_size, out) == 0 && out_size == shared.len && same(out, &shared));

	// ECDSA with r and s apart
	uint8_t r[66], s[66];
	bool valid = false;
	CHECK(ccec_signature_r_s_size(key) == size);
	CHECK(ccec_sign_composite(key, 32, q.data, r, s, rng) == 0);
	CHECK(ccec_verify_composite(ccec_ctx_pub(key), 32, q.data, r, s, &valid) == 0 && valid);
	CHECK(ccec_verify_composite(ccec_ctx_pub(key), 32, q.data + 1, r, s, &valid) == 0 && !valid);

	// compact keys: x, with the smaller y
	if (v->bits != 224) {
		CHECK(ccec_compact_import_pub_size(size) == v->bits && ccec_compact_import_priv_size(2 * size) == v->bits);
		CHECK(ccec_compact_generate_key(cp, rng, key) == 0);
		ccec_compact_export(1, out, key);
		CHECK(ccec_compact_import_priv(cp, 2 * size, out, other) == 0);
		CHECK(memcmp(ccec_ctx_x(key), ccec_ctx_x(other), 4 * ccec_ccn_size(cp)) == 0);
	}

	// blinding
	ccec_full_ctx_decl_cp(cp, blind);
	ccec_full_ctx_decl_cp(cp, unblind);
	ccec_pub_ctx_decl_cp(cp, blinded);
	ccec_pub_ctx_decl_cp(cp, back);
	CHECK(ccec_generate_blinding_keys(cp, rng, blind, unblind) == 0);
	CHECK(ccec_blind(rng, blind, peer_key, blinded) == 0 && ccec_unblind(rng, unblind, blinded, back) == 0);
	CHECK(memcmp(ccec_ctx_x(peer_key), ccec_ctx_x(back), 3 * ccec_ccn_size(cp)) == 0);
	CHECK(memcmp(ccec_ctx_x(peer_key), ccec_ctx_x(blinded), ccec_ccn_size(cp)) != 0);

	// ECIES
	static const uint32_t options[] = {ECIES_EXPORT_PUB_STANDARD | ECIES_EPH_PUBKEY_IN_SHAREDINFO1 | ECIES_LEGACY_IV, ECIES_EXPORT_PUB_STANDARD, ECIES_EXPORT_PUB_COMPACT};
	for (size_t i = 0; i < 3 - (v->bits == 224); ++i) {
		struct ccecies_gcm ecies;
		uint8_t text[40];
		size_t text_size = sizeof text;
		ccecies_encrypt_gcm_setup(&ecies, ccsha256_di(), rng, ccaes_gcm_encrypt_mode(), 16, 16, options[i]);
		out_size = ccecies_encrypt_gcm_ciphertext_size(ccec_ctx_pub(key), &ecies, sizeof text);
		CHECK(ccecies_encrypt_gcm(ccec_ctx_pub(key), &ecies, sizeof text, d.data, 3, "abc", 2, "de", &out_size, out) == 0);
		ccecies_encrypt_gcm_setup(&ecies, ccsha256_di(), rng, ccaes_gcm_decrypt_mode(), 16, 16, options[i]);
		CHECK(ccecies_decrypt_gcm_plaintext_size(key, &ecies, out_size) == sizeof text);
		CHECK(ccecies_decrypt_gcm(key, &ecies, out_size, out, 3, "abc", 2, "de", &text_size, text) == 0 && memcmp(text, d.data, sizeof text) == 0);
		CHECK(ccecies_decrypt_gcm(key, &ecies, out_size, out, 3, "abc", 2, "df", &text_size, text) != 0);
	}
}

static void* z_alloc(void* ctx, size_t size) { return malloc(size); }
static void* z_realloc(void* ctx, size_t old, void* p, size_t size) { return realloc(p, size); }
static void z_free(void* ctx, size_t size, void* p) { free(p); }

static void test_rsa_and_numbers(struct ccrng_state* rng) {
	static struct ccz_class class = {NULL, z_alloc, z_realloc, z_free};
	const cc_size n = ccn_nof(1024);
	const uint8_t e[] = {1, 0, 1};
	uint8_t m[128], d[128], p[64], q[64], m2[128], d2[128], p2[64], q2[64], small[4];
	size_t m_size = sizeof m, d_size = sizeof d, p_size = sizeof p, q_size = sizeof q;

	ccrsa_full_ctx_decl(ccn_sizeof_n(n), key);
	ccrsa_full_ctx_decl(ccn_sizeof_n(n), recovered);
	ccrsa_ctx_n(key) = ccrsa_ctx_n(recovered) = n;
	CHECK(ccrsa_generate_key(1024, key, sizeof e, e, rng) == 0);
	CHECK(ccrsa_get_fullkey_components(key, m, &m_size, d, &d_size, p, &p_size, q, &q_size) == 0);
	CHECK(ccrsa_recover_priv(recovered, m_size, m, sizeof e, e, d_size, d, rng) == 0);

	size_t m2_size = sizeof m2, d2_size = sizeof d2, p2_size = sizeof p2, q2_size = sizeof q2, small_size = sizeof small;
	CHECK(ccrsa_get_fullkey_components(recovered, m2, &m2_size, d2, &d2_size, p2, &p2_size, q2, &q2_size) == 0);
	CHECK(m2_size == m_size && memcmp(m, m2, m_size) == 0);
	CHECK(memcmp(p, p2, p_size) == 0 || memcmp(p, q2, p_size) == 0);
	CHECK(ccrsa_get_pubkey_components(ccrsa_ctx_public(key), m2, &m2_size, small, &small_size) == 0 && small_size == 3 && memcmp(small, e, 3) == 0);
	d[d_size - 1] ^= 2;
	CHECK(ccrsa_recover_priv(recovered, m_size, m, sizeof e, e, d_size, d, rng) != 0);

	ccz a, b, r;
	ccz_init(&class, &a);
	ccz_init(&class, &b);
	ccz_init(&class, &r);
	ccz_read_uint(&a, p_size, p);
	ccz_read_uint(&b, m_size, m);
	CHECK(ccz_is_prime(&a, 10) && !ccz_is_prime(&b, 10));
	ccz_gcd(&r, &a, &b);
	CHECK(ccz_cmp(&r, &a) == 0);
	ccz_lcm(&r, &a, &b);
	CHECK(ccz_cmp(&r, &b) == 0);
	CHECK(ccz_invmod(&r, &a, &b) != 0);
	ccz_read_uint(&b, q_size, q);
	CHECK(ccz_invmod(&r, &a, &b) == 0);
	ccz_mulmod(&r, &r, &a, &b);
	CHECK(ccz_is_one(&r));
	ccz_free(&a);
	ccz_free(&b);
	ccz_free(&r);
}

// d * u + v and u * P + v * G are the two halves of the same key, and nothing but the entropy decides which
static void test_diversify(size_t bits, struct ccrng_state* rng) {
	const ccec_const_cp_t cp = ccec_get_cp(bits);
	const size_t size = 2 * ccec_diversify_min_entropy_len(cp);
	uint8_t entropy[size], a[200], b[200];
	ccec_full_ctx_decl_cp(cp, key);
	ccec_full_ctx_decl_cp(cp, full);
	ccec_pub_ctx_decl_cp(cp, pub);

	CHECK(size == 2 * ((bits + 7) / 8 + 8));
	CHECK(ccec_generate_key(cp, rng, key) == 0);
	for (int i = 0; i < 4; ++i) {
		if (i < 3)
			CHECK(ccrng_generate(rng, size, entropy) == 0);
		if (i == 1)
			memset(entropy, 0xff, size);
		if (i == 2)
			memset(entropy, 0, size); // u = v = 1
		CHECK(ccec_diversify_priv_twin(cp, ccec_ctx_k(key), size, entropy, rng, full) == 0);
		CHECK(ccec_diversify_pub_twin(cp, ccec_ctx_pub(key), size, entropy, rng, pub) == 0);
		CHECK(ccec_validate_pub(pub));
		ccec_export_pub(ccec_ctx_pub(full), a);
		ccec_export_pub(pub, b);
		CHECK(memcmp(a, b, ccec_export_pub_size(pub)) == 0);
		if (i == 2) {
			cc_unit one_more[ccec_cp_n(cp)];
			ccn_add1(ccec_cp_n(cp), one_more, ccec_ctx_k(key), 1);
			CHECK(ccn_cmp(ccec_cp_n(cp), one_more, ccec_ctx_k(full)) == 0);
		}
	}
	CHECK(ccec_diversify_priv_twin(cp, ccec_ctx_k(key), size - 2, entropy, rng, full) != 0);
	CHECK(ccec_diversify_pub_twin(cp, ccec_ctx_pub(key), size + 1, entropy, rng, pub) != 0);
}

static void test_uniform(struct ccrng_state* rng) {
	static const uint64_t bounds[] = {1, 2, 3, 10, 256, 257, (UINT64_C(1) << 63) + 1, UINT64_MAX};
	uint64_t number = 7;

	CHECK(ccrng_uniform(rng, 0, &number) != 0 && number == 7);
	for (size_t i = 0; i < sizeof bounds / sizeof bounds[0]; ++i)
		for (int j = 0; j < 100; ++j)
			CHECK(ccrng_uniform(rng, bounds[i], &number) == 0 && number < bounds[i]);
	// with a remainder of 64 bits by this bound, two of three numbers would be in its lower half
	const uint64_t bound = UINT64_C(3) << 62;
	int low = 0;
	for (int j = 0; j < 3000; ++j)
		low += ccrng_uniform(rng, bound, &number) == 0 && number < bound / 2;
	CHECK(low > 1300 && low < 1700);
}

// RFC 1319 A.5, and the state in the middle of a message, which CommonCrypto keeps in a CC_MD2_CTX of its own
static void test_md2(void) {
	static const char* const vectors[][2] = {
		{"", "8350e5a3e24c153df2275c9f80692773"},
		{"abc", "da853b0d3f88d99b30283a69e6ded6bb"},
		{"12345678901234567890123456789012345678901234567890123456789012345678901234567890", "d5976f79d83d3a0dc9806c3c66f3efd8"},
	};
	const struct ccdigest_info* di = &ccmd2_ltc_di;
	uint8_t out[16];
	for (size_t i = 0; i < 3; ++i) {
		const struct bytes expected = unhex(vectors[i][1]);
		ccdigest(di, strlen(vectors[i][0]), vectors[i][0], out);
		CHECK(same(out, &expected));
	}
	// the first block of the message above alone: digest state, then the checksum at 48
	const struct bytes state = unhex("ab5d4cd55485c510428f0168c0f9e1f1"), checksum = unhex("4e9c2605be86532af3c899ce11d4efcb");
	ccdigest_di_decl(di, ctx);
	ccdigest_init(di, ctx);
	ccdigest_update(di, ctx, 16, vectors[2][0]);
	CHECK(same(ccdigest_state_u8(di, ctx), &state) && same(ccdigest_state_u8(di, ctx) + 48, &checksum));
}

// RSA keys are made with the larger prime first, whatever order they come in, and not from one prime twice
static void test_rsa_primes(struct ccrng_state* rng) {
	static const uint8_t e[] = {1, 0, 1};
	const cc_size n = ccn_nof(1024);
	ccrsa_full_ctx_decl(ccn_sizeof_n(n), key);
	ccrsa_full_ctx_decl(ccn_sizeof_n(n), again);
	uint8_t p[64], q[64];
	for (int i = 0; i < 6; ++i) {
		CHECK(ccrsa_generate_key(1024, key, sizeof e, e, rng) == 0);
		const cc_size h = cczp_n(ccrsa_ctx_private_zp(key));
		CHECK(ccn_cmp(h, cczp_prime(ccrsa_ctx_private_zp(key)), cczp_prime(ccrsa_ctx_private_zq(key))) > 0);
		ccn_write_uint_padded(h, cczp_prime(ccrsa_ctx_private_zp(key)), 64, p);
		ccn_write_uint_padded(h, cczp_prime(ccrsa_ctx_private_zq(key)), 64, q);
		ccrsa_ctx_n(again) = n;
		CHECK(ccrsa_make_priv(again, sizeof e, e, 64, q, 64, p) == 0);
		CHECK(ccn_cmp(n, ccrsa_ctx_d(key), ccrsa_ctx_d(again)) == 0);
		CHECK(ccn_cmp(h, ccrsa_ctx_private_qinv(key), ccrsa_ctx_private_qinv(again)) == 0);
		ccrsa_ctx_n(again) = n;
		CHECK(ccrsa_make_priv(again, sizeof e, e, 64, p, 64, p) != 0);
		// 3 * an odd number is no prime
		uint8_t composite[64];
		unsigned carry = 0;
		q[0] = 0x3f;
		for (int j = 63; j >= 0; --j)
			composite[j] = (uint8_t)(carry += 3 * q[j]), carry >>= 8;
		ccrsa_ctx_n(again) = n;
		CHECK(ccrsa_make_priv(again, sizeof e, e, 64, p, 64, composite) != 0);
	}
}

int main(void) {
	struct ccrng_state* rng = ccrng(NULL);
	uint8_t out[64];

	for (size_t i = 0; i < sizeof ec_vectors / sizeof ec_vectors[0]; ++i)
		test_ec(&ec_vectors[i], rng);
	test_rsa_and_numbers(rng);
	test_rsa_primes(rng);
	test_uniform(rng);
	test_md2();
	test_diversify(256, rng);
	test_diversify(384, rng);
	test_diversify(521, rng);

	struct bytes own = unhex(x25519_private), peer = unhex(x25519_peer), shared = unhex(x25519_shared);
	ccec25519key secret;
	CHECK(cccurve25519(secret, own.data, peer.data) == 0 && same(secret, &shared));
	memset(peer.data, 0, 32);
	CHECK(cccurve25519(secret, own.data, peer.data) != 0);

	static const uint8_t der_numbers[][12] = {{2, 1, 0}, {2, 1, 127}, {2, 2, 0, 128}, {2, 2, 1, 0}, {2, 9, 0, 255, 255, 255, 255, 255, 255, 255, 255}};
	static const uint64_t numbers[] = {0, 127, 128, 256, UINT64_MAX};
	for (size_t i = 0; i < 5; ++i) {
		const size_t size = ccder_sizeof_uint64(numbers[i]);
		CHECK(size == 2u + der_numbers[i][1]);
		CHECK(ccder_encode_uint64(numbers[i], out, out + size) == out && memcmp(out, der_numbers[i], size) == 0);
		CHECK(ccder_encode_uint64(numbers[i], out, out + size - 1) == NULL);
	}

	uint8_t des_key[8] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0}, text[13], iv[8] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
	const struct bytes odd = unhex("133457799bbcdff1"), checksum = unhex(des_checksum);
	for (size_t i = 0; i < sizeof text; ++i)
		text[i] = (uint8_t)i;
	ccdes_key_set_odd_parity(des_key, sizeof des_key);
	CHECK(same(des_key, &odd));
	const uint32_t last = ccdes_cbc_cksum(text, out, sizeof text, des_key, sizeof des_key, iv);
	CHECK(same(out, &checksum) && last == ((uint32_t)out[4] << 24 | out[5] << 16 | out[6] << 8 | out[7]));

	const struct bytes parameters = unhex(dh_parameters);
	const cc_size n = ccder_decode_dhparam_n(parameters.data, parameters.data + parameters.len);
	CHECK(n == ccn_nof(768));
	cc_unit storage[ccn_nof_size(ccdh_gp_size(ccn_sizeof_n(ccn_nof(768))))] __attribute__((aligned(16)));
	ccdh_gp_t gp = (ccdh_gp_t)(ccdh_gp*)storage;
	CCDH_GP_N(gp) = n;
	CHECK(ccder_decode_dhparams(gp, parameters.data, parameters.data + parameters.len) == parameters.data + parameters.len);
	CHECK(ccder_decode_dhparams(gp, parameters.data, parameters.data + parameters.len - 1) == NULL);

	printf("%s: %d checks, %d failures\n", failures ? "FAIL" : "ok", checks, failures);
	return failures != 0;
}
