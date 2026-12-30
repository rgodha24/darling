#include <corecrypto/cc_priv.h>
#include <corecrypto/ccrng.h>
#include <stdio.h>
#include <corecrypto/ccrng_system.h>

struct ccrng_system_state ccrng_global_system_rng_instance = {0};

struct ccrng_state* ccrng(int* error) {
	// we're basically using `fd` as a boolean for whether it's initialized or not
	// i mean, it's not like our implementation of the system RNG is using it ¯\_(ツ)_/¯
	if (ccrng_global_system_rng_instance.fd == 0) {
		if (ccrng_system_init(&ccrng_global_system_rng_instance)) {
			if (error)
				*error = 1;
			return NULL;
		}
		ccrng_global_system_rng_instance.fd = 1;
	}

	if (error)
		*error = 0;

	return (struct ccrng_state*)&ccrng_global_system_rng_instance;
};

// 0 <= *rand < bound, all as likely. The high half of a random number times bound is in this range; the numbers with a low half
// below 2^64 mod bound are drawn again, which leaves the same count of them for every result.
int ccrng_uniform(struct ccrng_state *rng, uint64_t bound, uint64_t *rand) {
	if (bound == 0)
		return CCERR_PARAMETER;

	const uint64_t uneven = -bound % bound;
	unsigned __int128 product;
	do {
		uint64_t number;
		const int status = ccrng_generate(rng, sizeof number, &number);
		if (status != CCERR_OK)
			return status;
		product = (unsigned __int128)number * bound;
	} while ((uint64_t)product < uneven);
	*rand = (uint64_t)(product >> 64);
	return CCERR_OK;
}
