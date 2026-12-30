#ifndef CC_PRIVATE_CCEC_MULTIPLY_H
#define CC_PRIVATE_CCEC_MULTIPLY_H

#include <corecrypto/ccec.h>
#include <corecrypto/ccn.h>
#include <corecrypto/private/dbn.h>

/* k * (x, y). All three are ccec_cp_n(cp) units, and (x, y) is a point of the curve in reduced affine coordinates. */
struct ccec_term {
	const cc_unit *k, *x, *y;
};

#define CCEC_MAX_TERMS 2

/*
 * (x, y) = the sum of up to CCEC_MAX_TERMS terms, in reduced affine coordinates. x and y may be the units of a term.
 * The time and the memory accesses depend on the curve and the number of terms, not on the scalars or the points.
 * Fails when the sum is the point at infinity, which has no such coordinates, and when there is no memory.
 */
DBN_HIDDEN int ccec_multiply(ccec_const_cp_t cp, cc_unit *x, cc_unit *y, size_t count, const struct ccec_term *terms);

#endif // CC_PRIVATE_CCEC_MULTIPLY_H
