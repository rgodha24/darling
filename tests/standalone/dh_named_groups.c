/*
 * The named Diffie-Hellman groups of RFC 2409, RFC 3526, RFC 7919 and
 * RFC 5114: for every one, p and q are prime, q divides p - 1, sizes and l
 * are as the RFC gives them, g^q mod p == 1, and key agreement works.
 *
 * The MODP groups of RFC 2409 and RFC 3526 are the ffdhe groups of RFC 7919
 * for 2048 bits and above: generator 2 and q = (p - 1)/2. RFC 5114 gives p,
 * g and q; the three groups are compared with the values its sections 2.1
 * to 2.3 print.
 *
 * Build and run from the repository root:
 *   tests/standalone/build.sh dh_named_groups
 */
#include <corecrypto/ccdh.h>
#include <corecrypto/ccdh_gp.h>
#include <corecrypto/ccrng.h>
#include <corecrypto/ccz.h>
#include <corecrypto/private/dbn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL line %d: %s: %s\n", __LINE__, what, #cond); failures++; } } while (0)

static void *z_alloc(void *ctx, size_t size) { (void)ctx; return malloc(size); }
static void *z_realloc(void *ctx, size_t old, void *p, size_t size) { (void)ctx; (void)old; return realloc(p, size); }
static void z_free(void *ctx, size_t size, void *p) { (void)ctx; (void)size; free(p); }
static struct ccz_class zclass = { NULL, z_alloc, z_realloc, z_free };

static size_t from_hex(const char *hex, uint8_t *out)
{
	size_t n = strlen(hex) / 2;
	for (size_t i = 0; i < n; i++) {
		unsigned v;
		sscanf(hex + 2 * i, "%2x", &v);
		out[i] = (uint8_t)v;
	}
	return n;
}

static int same_integer(const uint8_t *a, size_t an, const uint8_t *b, size_t bn)
{
	while (an && !*a) { a++; an--; }
	while (bn && !*b) { b++; bn--; }
	return an == bn && memcmp(a, b, an) == 0;
}

static void ccz_from_units(ccz *z, cc_size n, const cc_unit *x)
{
	uint8_t buf[1024];
	ccn_write_uint(n, x, n * sizeof(cc_unit), buf);
	ccz_init(&zclass, z);
	ccz_read_uint(z, n * sizeof(cc_unit), buf);
}

static int is_prime(cc_size n, const cc_unit *x)
{
	ccz z;
	ccz_from_units(&z, n, x);
	bool prime = ccz_is_prime(&z, 8);
	ccz_free(&z);
	return prime;
}

/* p = k * q + 1 for some integer k, and g^q mod p == 1 */
static void check_group_algebra(const char *name, cc_size n, const cc_unit *p,
                                const cc_unit *g, const cc_unit *q)
{
	ccz pz, gz, qz, rz, rem;
	ccz_from_units(&pz, n, p);
	ccz_from_units(&gz, n, g);
	ccz_from_units(&qz, n, q);
	ccz_init(&zclass, &rz);
	ccz_init(&zclass, &rem);
	ccz_subi(&rz, &pz, 1);
	ccz_divmod(NULL, &rem, &rz, &qz);
	CHECK(ccz_is_zero(&rem), name);
	CHECK(ccz_expmod(&rz, &gz, &qz, &pz) == 0 && ccz_cmpi(&rz, 1) == 0, name);
	CHECK(ccz_cmpi(&gz, 1) > 0 && ccz_cmp(&gz, &pz) < 0, name);
	ccz_free(&pz); ccz_free(&gz); ccz_free(&qz); ccz_free(&rz); ccz_free(&rem);
}

static void check_hex(const char *name, const cc_unit *x, cc_size n, const char *hex)
{
	uint8_t actual[1024], expected[1024];
	size_t elen = from_hex(hex, expected);
	size_t alen = ccn_write_uint_size(n, x);
	ccn_write_uint(n, x, alen, actual);
	CHECK(same_integer(actual, alen, expected, elen), name);
}

static void test_group(const char *name, ccdh_const_gp_t gp, size_t bits, size_t qbits,
                       cc_size l, const char *p_hex, const char *g_hex, const char *q_hex)
{
	const cc_size n = ccdh_gp_n(gp);
	const cc_unit *p = ccdh_gp_prime(gp);
	const cc_unit *g = ccdh_gp_g(gp);
	const cc_unit *q = g + n;
	const cc_size gl = *(const cc_size *)(q + n);

	CHECK(ccdh_ccn_size(gp) == bits / 8, name);
	CHECK(ccn_bitlen(n, p) == bits, name);
	CHECK(!dbn_is_zero(n, q) && ccn_bitlen(n, q) == qbits, name);
	CHECK(gl == l, name);
	CHECK(is_prime(n, p), name);
	CHECK(is_prime(n, q), name);
	check_group_algebra(name, n, p, g, q);
	if (p_hex) check_hex(name, p, n, p_hex);
	if (g_hex) check_hex(name, g, n, g_hex);
	if (q_hex) check_hex(name, q, n, q_hex);

	struct ccrng_state *rng = ccrng(NULL);
	ccdh_full_ctx *a = calloc(1, ccdh_full_ctx_size(ccn_sizeof_n(n)));
	ccdh_full_ctx *b = calloc(1, ccdh_full_ctx_size(ccn_sizeof_n(n)));
	ccdh_pub_ctx *pub = calloc(1, ccdh_pub_ctx_size(ccn_sizeof_n(n)));
	uint8_t out[1024], sa[1024], sb[1024];
	size_t la = sizeof(sa), lb = sizeof(sb);
	CHECK(ccdh_generate_key(gp, rng, (ccdh_full_ctx_t)a) == 0, name);
	CHECK(ccdh_generate_key(gp, rng, (ccdh_full_ctx_t)b) == 0, name);
	/* the private value is in [1, q - 1] */
	cc_unit *xa = ccdh_ctx_y(a) + n;
	CHECK(!dbn_is_zero(n, xa) && dbn_less(n, xa, q), name);
	ccdh_export_pub((ccdh_pub_ctx_t)b, out);
	CHECK(ccdh_import_pub(gp, ccdh_export_pub_size((ccdh_pub_ctx_t)b), out, (ccdh_pub_ctx_t)pub) == 0, name);
	CHECK(ccdh_compute_shared_secret((ccdh_full_ctx_t)a, (ccdh_pub_ctx_t)pub, &la, sa, rng) == 0, name);
	ccdh_export_pub((ccdh_pub_ctx_t)a, out);
	CHECK(ccdh_import_pub(gp, ccdh_export_pub_size((ccdh_pub_ctx_t)a), out, (ccdh_pub_ctx_t)pub) == 0, name);
	CHECK(ccdh_compute_shared_secret((ccdh_full_ctx_t)b, (ccdh_pub_ctx_t)pub, &lb, sb, rng) == 0, name);
	CHECK(la == lb && la > 0 && memcmp(sa, sb, la) == 0, name);
	free(a); free(b); free(pub);
}

static void test_rfc5114(void)
{
	{
		ccdh_const_gp_t gp = ccdh_gp_rfc5114_MODP_1024_160();
		const char *p = "b10b8f96a080e01dde92de5eae5d54ec52c99fbcfb06a3c69a6a9dca52d23b616073e28675a23d189838ef1e2ee652c0"
	  "13ecb4aea906112324975c3cd49b83bfaccbdd7d90c4bd7098488e9c219a73724effd6fae5644738faa31a4ff55bccc0"
	  "a151af5f0dc8b4bd45bf37df365c1a65e68cfda76d4da708df1fb2bc2e4a4371";
		const char *g = "a4d1cbd5c3fd34126765a442efb99905f8104dd258ac507fd6406cff14266d31266fea1e5c41564b777e690f5504f213"
	  "160217b4b01b886a5e91547f9e2749f4d7fbd7d3b9a92ee1909d0d2263f80a76a6a24c087a091f531dbf0a0169b6a28a"
	  "d662a4d18e73afa32d779d5918d08bc8858f4dcef97c2a24855e6eeb22b3b2e5";
		const char *q = "f518aa8781a8df278aba4e7d64b7cb9d49462353";
		test_group("RFC 5114 1024-bit p / 160-bit q", gp, 1024, 160, 160, p, g, q);
	}
	{
		ccdh_const_gp_t gp = ccdh_gp_rfc5114_MODP_2048_224();
		const char *p = "ad107e1e9123a9d0d660faa79559c51fa20d64e5683b9fd1b54b1597b61d0a75e6fa141df95a56dbaf9a3c407ba1df15"
	  "eb3d688a309c180e1de6b85a1274a0a66d3f8152ad6ac2129037c9edefda4df8d91e8fef55b7394b7ad5b7d0b6c12207"
	  "c9f98d11ed34dbf6c6ba0b2c8bbc27be6a00e0a0b9c49708b3bf8a317091883681286130bc8985db1602e714415d9330"
	  "278273c7de31efdc7310f7121fd5a07415987d9adc0a486dcdf93acc44328387315d75e198c641a480cd86a1b9e587e8"
	  "be60e69cc928b2b9c52172e413042e9b23f10b0e16e79763c9b53dcf4ba80a29e3fb73c16b8e75b97ef363e2ffa31f71"
	  "cf9de5384e71b81c0ac4dffe0c10e64f";
		const char *g = "ac4032ef4f2d9ae39df30b5c8ffdac506cdebe7b89998caf74866a08cfe4ffe3a6824a4e10b9a6f0dd921f01a70c4afa"
	  "ab739d7700c29f52c57db17c620a8652be5e9001a8d66ad7c17669101999024af4d027275ac1348bb8a762d0521bc98a"
	  "e247150422ea1ed409939d54da7460cdb5f6c6b250717cbef180eb34118e98d119529a45d6f834566e3025e316a330ef"
	  "bb77a86f0c1ab15b051ae3d428c8f8acb70a8137150b8eeb10e183edd19963ddd9e263e4770589ef6aa21e7f5f2ff381"
	  "b539cce3409d13cd566afbb48d6c019181e1bcfe94b30269edfe72fe9b6aa4bd7b5a0f1c71cfff4c19c418e1f6ec0179"
	  "81bc087f2a7065b384b890d3191f2bfa";
		const char *q = "801c0d34c58d93fe997177101f80535a4738cebcbf389a99b36371eb";
		test_group("RFC 5114 2048-bit p / 224-bit q", gp, 2048, 224, 224, p, g, q);
	}
	{
		ccdh_const_gp_t gp = ccdh_gp_rfc5114_MODP_2048_256();
		const char *p = "87a8e61db4b6663cffbbd19c651959998ceef608660dd0f25d2ceed4435e3b00e00df8f1d61957d4faf7df4561b2aa30"
	  "16c3d91134096faa3bf4296d830e9a7c209e0c6497517abd5a8a9d306bcf67ed91f9e6725b4758c022e0b1ef4275bf7b"
	  "6c5bfc11d45f9088b941f54eb1e59bb8bc39a0bf12307f5c4fdb70c581b23f76b63acae1caa6b7902d52526735488a0e"
	  "f13c6d9a51bfa4ab3ad8347796524d8ef6a167b5a41825d967e144e5140564251ccacb83e6b486f6b3ca3f7971506026"
	  "c0b857f689962856ded4010abd0be621c3a3960a54e710c375f26375d7014103a4b54330c198af126116d2276e11715f"
	  "693877fad7ef09cadb094ae91e1a1597";
		const char *g = "3fb32c9b73134d0b2e77506660edbd484ca7b18f21ef205407f4793a1a0ba12510dbc15077be463fff4fed4aac0bb555"
	  "be3a6c1b0c6b47b1bc3773bf7e8c6f62901228f8c28cbb18a55ae31341000a650196f931c77a57f2ddf463e5e9ec144b"
	  "777de62aaab8a8628ac376d282d6ed3864e67982428ebc831d14348f6f2f9193b5045af2767164e1dfc967c1fb3f2e55"
	  "a4bd1bffe83b9c80d052b985d182ea0adb2a3b7313d3fe14c8484b1e052588b9b7d2bbd2df016199ecd06e1557cd0915"
	  "b3353bbb64e0ec377fd028370df92b52c7891428cdc67eb6184b523d1db246c32f63078490f00ef8d647d148d4795451"
	  "5e2327cfef98c582664b4c0f6cc41659";
		const char *q = "8cf83642a709a097b447997640129da299b1a47d1eb3750ba308b0fe64f5fbd3";
		test_group("RFC 5114 2048-bit p / 256-bit q", gp, 2048, 256, 256, p, g, q);
	}
}

static void test_modp(void)
{
	struct { const char *name, *p_hex; ccdh_const_gp_t (*get)(void); size_t bits; } modp[] = {
		{ "rfc2409 group 2", "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A0879"
		    "8E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B"
		    "0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE65381FFFFFFFFFFFFFFFF", ccdh_gp_rfc2409group02, 1024 },
		{ "rfc3526 group 5", "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A0879"
		    "8E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B"
		    "0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA4836"
		    "1C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804"
		    "F1746C08CA237327FFFFFFFFFFFFFFFF", ccdh_gp_rfc3526group05, 1536 },
		{ "rfc3526 group 14 / rfc7919 ffdhe2048", "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A0879"
		    "8E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B"
		    "0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA4836"
		    "1C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804"
		    "F1746C08CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF6"
		    "955817183995497CEA956AE515D2261898FA051015728E5A8AACAA68FFFFFFFFFFFFFFFF", ccdh_gp_rfc3526group14, 2048 },
		{ "rfc3526 group 15 / rfc7919 ffdhe3072", NULL, ccdh_gp_rfc3526group15, 3072 },
		{ "rfc3526 group 16 / rfc7919 ffdhe4096", NULL, ccdh_gp_rfc3526group16, 4096 },
		{ "rfc3526 group 17 / rfc7919 ffdhe6144", NULL, ccdh_gp_rfc3526group17, 6144 },
		{ "rfc3526 group 18 / rfc7919 ffdhe8192", NULL, ccdh_gp_rfc3526group18, 8192 },
	};
	for (size_t i = 0; i < sizeof(modp) / sizeof(modp[0]); i++) {
		ccdh_const_gp_t gp = modp[i].get();
		test_group(modp[i].name, gp, modp[i].bits, modp[i].bits - 1, 0, modp[i].p_hex, NULL, NULL);
		const cc_size n = ccdh_gp_n(gp);
		CHECK(ccn_bitlen(n, ccdh_gp_g(gp)) == 2 && ccdh_gp_g(gp)[0] == 2, modp[i].name);
		CHECK(ccn_bitlen(n, ccdh_gp_g(gp) + n) == modp[i].bits - 1, modp[i].name);
	}
}

int main(void)
{
	test_rfc5114();
	test_modp();
	if (failures) {
		printf("%d failures\n", failures);
		return 1;
	}
	printf("all named groups ok\n");
	return 0;
}
