#include <corecrypto/ccdh_gp.h>
#include <corecrypto/cc.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "ccdh_modp_groups.h"
#include <corecrypto/private/ccstubs.h>

/*
 * The MODP groups of RFC 2409 section 6.2, RFC 3526 and RFC 5114, and the
 * SRP groups of RFC 5054 (still stubs). Each group is built the first time it
 * is asked for, in static storage laid out as ccdh.h describes (cczp header,
 * prime, reciprocal, g, q, l).
 *
 * The prime, generator and order of the groups come from
 * src/ccdh_modp_groups.h. RFC 3526 gives no order; its primes are safe primes,
 * so q is (p-1)/2, the subgroup RFC 7919 specifies. RFC 5114 gives p, g and
 * the prime order q, with the private value length l equal to the bit length
 * of q.
 */

#define MODP_UNITS(bits) ccn_nof(bits)
#define MODP_STORAGE_UNITS(bits) \
	(ccn_nof_size(ccdh_gp_size(ccn_sizeof_n(MODP_UNITS(bits)))))

static void modp_build(cc_unit *storage, const uint8_t *prime, size_t prime_size,
                       const uint8_t *generator, size_t generator_size,
                       const uint8_t *order, size_t order_size, cc_size l)
{
	ccdh_gp_t gp = (ccdh_gp_t)(ccdh_gp *)storage;
	const cc_size n = ccn_nof_size(prime_size);
	cc_unit p[n], g[n], q[n];

	ccn_read_uint(n, p, prime_size, prime);
	ccn_read_uint(n, g, generator_size, generator);
	ccn_read_uint(n, q, order_size, order);
	if (ccdh_init_gp(gp, n, p, g, l) == 0)
		ccn_set(n, CCDH_GP_Q(gp), q);
	cc_clear(sizeof(p), p);
	cc_clear(sizeof(g), g);
	cc_clear(sizeof(q), q);
}

#define NAMED_GROUP(name, bits, l, function) \
	static cc_unit name##_storage[MODP_STORAGE_UNITS(bits)] __attribute__((aligned(16))); \
	static pthread_once_t name##_once = PTHREAD_ONCE_INIT; \
	static void name##_build(void) \
	{ \
		modp_build(name##_storage, modp_##name##_prime, sizeof(modp_##name##_prime), \
		           modp_##name##_generator, sizeof(modp_##name##_generator), \
		           modp_##name##_order, sizeof(modp_##name##_order), (l)); \
	} \
	ccdh_const_gp_t function(void) \
	{ \
		pthread_once(&name##_once, name##_build); \
		return (ccdh_const_gp_t)(const ccdh_gp *)name##_storage; \
	}

NAMED_GROUP(rfc2409group02, 1024, 0, ccdh_gp_rfc2409group02)
NAMED_GROUP(rfc3526group05, 1536, 0, ccdh_gp_rfc3526group05)
NAMED_GROUP(rfc3526group14, 2048, 0, ccdh_gp_rfc3526group14)
NAMED_GROUP(rfc3526group15, 3072, 0, ccdh_gp_rfc3526group15)
NAMED_GROUP(rfc3526group16, 4096, 0, ccdh_gp_rfc3526group16)
NAMED_GROUP(rfc3526group17, 6144, 0, ccdh_gp_rfc3526group17)
NAMED_GROUP(rfc3526group18, 8192, 0, ccdh_gp_rfc3526group18)
NAMED_GROUP(rfc5114_modp_1024_160, 1024, 160, ccdh_gp_rfc5114_MODP_1024_160)
NAMED_GROUP(rfc5114_modp_2048_224, 2048, 224, ccdh_gp_rfc5114_MODP_2048_224)
NAMED_GROUP(rfc5114_modp_2048_256, 2048, 256, ccdh_gp_rfc5114_MODP_2048_256)

// ccdh_const_gp_t is a pointer or a transparent union, depending on CORECRYPTO_USE_TRANSPARENT_UNION
#define CCDH_GP_STUB() \
	ccdh_const_gp_t none = {0}; \
	CC_STUB(none)

ccdh_const_gp_t ccsrp_gp_rfc5054_1024() {
	CCDH_GP_STUB();
}

ccdh_const_gp_t ccsrp_gp_rfc5054_2048() {
	CCDH_GP_STUB();
}

ccdh_const_gp_t ccsrp_gp_rfc5054_3072() {
	CCDH_GP_STUB();
}

ccdh_const_gp_t ccsrp_gp_rfc5054_4096() {
	CCDH_GP_STUB();
}

ccdh_const_gp_t ccsrp_gp_rfc5054_8192() {
	CCDH_GP_STUB();
}
