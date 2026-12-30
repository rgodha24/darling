/*
 * RSA private keys: the PKCS #1 encoding, signatures, encryption and key generation, against a key, signatures and
 * ciphertexts that OpenSSL made (ccrsa_private_key.h) and against themselves for generated keys. An argument is a
 * directory for the generated keys, for a check with another implementation:
 *   openssl rsa -inform DER -in <file> -check -noout
 */
#include <corecrypto/ccrsa.h>
#include <corecrypto/ccrsa_priv.h>
#include <corecrypto/ccrng_system.h>
#include <corecrypto/ccsha1.h>
#include <corecrypto/ccsha2.h>
#include <stdlib.h>
#include "cc_test_shim.h"
#include "ccrsa_private_key.h"

static struct ccrng_system_state system_rng;
static struct ccrng_state *rng = (struct ccrng_state *)&system_rng;
static const uint8_t message[] = "attack at dawn";

static ccrsa_full_ctx *import(const uint8_t *der, size_t size)
{
	const cc_size n = ccrsa_import_priv_n(size, der);
	if (n == 0)
		return NULL;
	ccrsa_full_ctx *key = calloc(1, ccrsa_full_ctx_size(ccn_sizeof_n(n)));
	ccrsa_ctx_n(key) = n;
	if (ccrsa_import_priv(key, size, der)) {
		free(key);
		return NULL;
	}
	return key;
}

static void round_trips(const char *what, ccrsa_full_ctx *key)
{
	ccrsa_pub_ctx_t pub = ccrsa_ctx_public((ccrsa_full_ctx_t)key);
	const size_t k = ccrsa_block_size(pub);
	const struct ccdigest_info *sha = k > 66 ? ccsha256_di() : ccsha1_di();
	uint8_t digest[32], sig[k], text[k];
	size_t len = k;
	bool valid = false;

	ccdigest(sha, sizeof message, message, digest);
	CC_CHECK(what, ccrsa_sign_pkcs1v15(key, sha->oid, sha->output_size, digest, &len, sig) == 0 && len == k
		&& ccrsa_verify_pkcs1v15(pub, sha->oid, sha->output_size, digest, len, sig, &valid) == 0 && valid, "PKCS #1 signature");
	len = k;
	valid = false;
	CC_CHECK(what, ccrsa_sign_pss(key, sha, sha, 20, rng, sha->output_size, digest, &len, sig) == 0
		&& ccrsa_verify_pss(pub, sha, sha, sha->output_size, digest, len, sig, 20, &valid) == 0 && valid, "PSS signature");
	digest[0] ^= 1;
	CC_CHECK(what, ccrsa_verify_pss(pub, sha, sha, sha->output_size, digest, len, sig, 20, &valid) == 0 && !valid, "PSS of another digest");

	for (size_t size = 0; size <= sizeof message; size += sizeof message) {
		size_t c = k, t = k;
		CC_CHECK(what, ccrsa_encrypt_eme_pkcs1v15(pub, rng, &c, sig, size, message) == 0
			&& ccrsa_decrypt_eme_pkcs1v15(key, &t, text, c, sig) == 0 && t == size && !memcmp(text, message, t), "PKCS #1 encryption");
		c = t = k;
		CC_CHECK(what, ccrsa_encrypt_oaep(pub, ccsha1_di(), rng, &c, sig, size, (uint8_t *)message, 3, (const uint8_t *)"tag") == 0
			&& ccrsa_decrypt_oaep(key, ccsha1_di(), &t, text, c, sig, 3, (const uint8_t *)"tag") == 0 && t == size && !memcmp(text, message, t), "OAEP");
		t = k;
		CC_CHECK(what, ccrsa_decrypt_oaep(key, ccsha1_di(), &t, text, c, sig, 3, (const uint8_t *)"tab") != 0, "OAEP of another label");
	}
}

static void shifts(void)
{
	const cc_unit s[3] = { 1, 2, 3 };
	cc_unit r[3];

	ccn_shift_right_multi(3, r, s, 0);
	CC_CHECK("shift right 0", !memcmp(r, s, sizeof s), "changed");
	ccn_shift_right_multi(3, r, s, CCN_UNIT_BITS);
	CC_CHECK("shift right a unit", r[0] == 2 && r[1] == 3 && r[2] == 0, "wrong");
	memcpy(r, s, sizeof s);
	ccn_shift_left_multi(3, r, r, CCN_UNIT_BITS + 1);
	CC_CHECK("shift left a unit and a bit, in place", r[0] == 0 && r[1] == 2 && r[2] == 4, "wrong");
}

int main(int argc, char **argv)
{
	ccrng_system_init(&system_rng);
	shifts();

	ccrsa_full_ctx *key = import(openssl_key, sizeof openssl_key);
	CC_CHECK("import", key != NULL, "refused");
	if (!key)
		CC_TEST_MAIN_END();

	uint8_t der[sizeof openssl_key], out[256];
	CC_CHECK("export", ccrsa_export_priv_size(key) == sizeof der && ccrsa_export_priv(key, sizeof der, der) == 0
		&& !memcmp(der, openssl_key, sizeof der), "not what was imported");
	CC_CHECK("export in a small buffer", ccrsa_export_priv(key, sizeof der - 1, der) != 0, "accepted");
	CC_CHECK("export public", ccrsa_export_pub_size(ccrsa_ctx_public((ccrsa_full_ctx_t)key)) == sizeof openssl_public
		&& ccrsa_export_pub(ccrsa_ctx_public((ccrsa_full_ctx_t)key), sizeof openssl_public, der) == 0
		&& !memcmp(der, openssl_public, sizeof openssl_public), "differs");
	CC_CHECK("public key as private", ccrsa_import_priv_n(sizeof openssl_public, openssl_public) == 0, "accepted");

	uint8_t digest[32];
	size_t len = sizeof out;
	bool valid = false;
	ccdigest(ccsha256_di(), sizeof message - 1, message, digest);
	CC_CHECK("sign", ccrsa_sign_pkcs1v15(key, ccsha256_di()->oid, 32, digest, &len, out) == 0 && len == sizeof openssl_signature
		&& !memcmp(out, openssl_signature, len), "not OpenSSL's signature");
	len = sizeof out - 1;
	CC_CHECK("sign in a small buffer", ccrsa_sign_pkcs1v15(key, ccsha256_di()->oid, 32, digest, &len, out) != 0, "accepted");
	CC_CHECK("verify PSS", ccrsa_verify_pss(ccrsa_ctx_public((ccrsa_full_ctx_t)key), ccsha256_di(), ccsha256_di(), 32, digest,
		sizeof openssl_pss, openssl_pss, 32, &valid) == 0 && valid, "OpenSSL's signature refused");
	len = sizeof out;
	CC_CHECK("decrypt PKCS #1", ccrsa_decrypt_eme_pkcs1v15(key, &len, out, sizeof openssl_encrypted, openssl_encrypted) == 0
		&& len == sizeof message - 1 && !memcmp(out, message, len), "OpenSSL's ciphertext refused");
	len = sizeof out;
	CC_CHECK("decrypt OAEP", ccrsa_decrypt_oaep(key, ccsha1_di(), &len, out, sizeof openssl_oaep, openssl_oaep, 0, NULL) == 0
		&& len == sizeof message - 1 && !memcmp(out, message, len), "OpenSSL's ciphertext refused");
	round_trips("OpenSSL's key", key);

	// a wrong dp: the result must not leave
	ccrsa_ctx_private_dp(key)[0] ^= 2;
	len = sizeof out;
	CC_CHECK("fault in the CRT", ccrsa_sign_pkcs1v15(key, ccsha256_di()->oid, 32, digest, &len, out) != 0, "signed");
	free(key);

	int accepted = 0;
	uint8_t bad[sizeof openssl_key];
	for (size_t size = 0; size < sizeof bad; size++) {
		uint8_t *cut = malloc(size + 1);
		memcpy(cut, openssl_key, size);
		key = import(cut, size);
		accepted += key != NULL;
		free(key);
		free(cut);
	}
	CC_CHECK("cut keys", accepted == 0, "%d accepted", accepted);
	memcpy(bad, openssl_key, sizeof bad);
	bad[40] ^= 1; // the modulus
	CC_CHECK("modulus that is not p * q", import(bad, sizeof bad) == NULL, "accepted");

	static const unsigned int sizes[] = { 512, 1023, 1024, 2048, 3072 };
	static const uint8_t f4[] = { 1, 0, 1 }, three[] = { 3 }, even[] = { 4 };
	for (int i = 0; i < 5; i++) {
		char name[32];
		snprintf(name, sizeof name, "generated %u", sizes[i]);
		key = calloc(1, ccrsa_full_ctx_size(ccn_sizeof(sizes[i])));
		const int small = i % 2;
		const int status = ccrsa_generate_fips186_key(sizes[i], key, small ? 1 : 3, small ? three : f4, rng, rng);
		CC_CHECK(name, status == 0 && ccn_bitlen(ccrsa_ctx_n(key), ccrsa_ctx_m(key)) == sizes[i], "status %d", status);
		if (status == 0) {
			round_trips(name, key);
			const size_t size = ccrsa_export_priv_size(key);
			uint8_t exported[size];
			ccrsa_full_ctx *again = ccrsa_export_priv(key, size, exported) == 0 ? import(exported, size) : NULL;
			CC_CHECK(name, again != NULL, "cannot be imported");
			free(again);
			if (argc > 1) {
				char path[1024];
				snprintf(path, sizeof path, "%s/%u.der", argv[1], sizes[i]);
				FILE *f = fopen(path, "wb");
				fwrite(exported, 1, size, f);
				fclose(f);
			}
		}
		free(key);
	}
	key = calloc(1, ccrsa_full_ctx_size(ccn_sizeof(1024)));
	CC_CHECK("even exponent", ccrsa_generate_fips186_key(1024, key, 1, even, rng, rng) != 0, "accepted");
	free(key);
	CC_TEST_MAIN_END();
}
