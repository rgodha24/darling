/* SPDX-License-Identifier: GPL-3.0-only */

/*
 * Scalar multiplication on the NIST prime curves.
 *
 * J. Renes, C. Costello, L. Batina, "Complete addition formulas for prime order elliptic curves" (Eurocrypt 2016,
 * https://eprint.iacr.org/2015/1060): algorithm 4 adds and algorithm 6 doubles for a = -3. They are right for all points
 * of a curve of prime order, equal points and the one at infinity too, so there is no special case and no branch. A point
 * is (X : Y : Z) with x = X / Z and y = Y / Z, and Z = 0 at infinity.
 */

#include <corecrypto/cc_error.h>
#include <corecrypto/private/ccec_extra.h>
#include <corecrypto/private/ccec_multiply.h>

#define WINDOW_BITS 4
#define TABLE_SIZE (1u << WINDOW_BITS)
#define MAX_UNITS ccn_nof(521)

typedef cc_unit element[MAX_UNITS];

struct point {
	element x, y, z;
};

// arithmetic modulo the prime of the curve, on numbers in Montgomery form
struct field {
	cc_size n;
	struct dbn_mont mont;
	cc_unit storage[DBN_MONT_UNITS(MAX_UNITS)];
	element b, one;
};

static void mul(const struct field* f, cc_unit* r, const cc_unit* a, const cc_unit* b) {
	dbn_mont_mul(&f->mont, r, a, b);
}

static void add(const struct field* f, cc_unit* r, const cc_unit* a, const cc_unit* b) {
	dbn_add_mod(f->n, r, a, b, f->mont.m);
}

static void sub(const struct field* f, cc_unit* r, const cc_unit* a, const cc_unit* b) {
	dbn_sub_mod(f->n, r, a, b, f->mont.m);
}

// algorithm 4: r = p + q; r may be p or q
static void add_points(const struct field* f, struct point* r, const struct point* p, const struct point* q) {
	element t0, t1, t2, t3, t4, x, y, z;

	mul(f, t0, p->x, q->x);
	mul(f, t1, p->y, q->y);
	mul(f, t2, p->z, q->z);
	add(f, t3, p->x, p->y);
	add(f, t4, q->x, q->y);
	mul(f, t3, t3, t4);
	add(f, t4, t0, t1);
	sub(f, t3, t3, t4);
	add(f, t4, p->y, p->z);
	add(f, x, q->y, q->z);
	mul(f, t4, t4, x);
	add(f, x, t1, t2);
	sub(f, t4, t4, x);
	add(f, x, p->x, p->z);
	add(f, y, q->x, q->z);
	mul(f, x, x, y);
	add(f, y, t0, t2);
	sub(f, y, x, y);
	mul(f, z, f->b, t2);
	sub(f, x, y, z);
	add(f, z, x, x);
	add(f, x, x, z);
	sub(f, z, t1, x);
	add(f, x, t1, x);
	mul(f, y, f->b, y);
	add(f, t1, t2, t2);
	add(f, t2, t1, t2);
	sub(f, y, y, t2);
	sub(f, y, y, t0);
	add(f, t1, y, y);
	add(f, y, t1, y);
	add(f, t1, t0, t0);
	add(f, t0, t1, t0);
	sub(f, t0, t0, t2);
	mul(f, t1, t4, y);
	mul(f, t2, t0, y);
	mul(f, y, x, z);
	add(f, r->y, y, t2);
	mul(f, x, t3, x);
	sub(f, r->x, x, t1);
	mul(f, z, t4, z);
	mul(f, t1, t3, t0);
	add(f, r->z, z, t1);
}

// algorithm 6: p = p + p
static void double_point(const struct field* f, struct point* p) {
	element t0, t1, t2, t3, x, y, z;

	mul(f, t0, p->x, p->x);
	mul(f, t1, p->y, p->y);
	mul(f, t2, p->z, p->z);
	mul(f, t3, p->x, p->y);
	add(f, t3, t3, t3);
	mul(f, z, p->x, p->z);
	add(f, z, z, z);
	mul(f, y, f->b, t2);
	sub(f, y, y, z);
	add(f, x, y, y);
	add(f, y, x, y);
	sub(f, x, t1, y);
	add(f, y, t1, y);
	mul(f, y, x, y);
	mul(f, x, x, t3);
	add(f, t3, t2, t2);
	add(f, t2, t2, t3);
	mul(f, z, f->b, z);
	sub(f, z, z, t2);
	sub(f, z, z, t0);
	add(f, t3, z, z);
	add(f, z, z, t3);
	add(f, t3, t0, t0);
	add(f, t0, t3, t0);
	sub(f, t0, t0, t2);
	mul(f, t0, t0, z);
	add(f, y, y, t0);
	mul(f, t0, p->y, p->z);
	add(f, t0, t0, t0);
	mul(f, z, t0, z);
	sub(f, p->x, x, z);
	mul(f, z, t0, t1);
	add(f, z, z, z);
	add(f, p->z, z, z);
	ccn_set(f->n, p->y, y);
}

// r = table[index], reading every entry
static void read_table(cc_size n, struct point* r, const struct point* table, cc_unit index) {
	cc_clear(sizeof(*r), r);
	for (cc_unit i = 0; i < TABLE_SIZE; ++i) {
		const cc_unit difference = i ^ index;
		const cc_unit hit = ((difference | (0 - difference)) >> (CCN_UNIT_BITS - 1)) - 1;
		for (cc_size j = 0; j < n; ++j) {
			r->x[j] |= table[i].x[j] & hit;
			r->y[j] |= table[i].y[j] & hit;
			r->z[j] |= table[i].z[j] & hit;
		}
	}
}

int ccec_multiply(ccec_const_cp_t cp, cc_unit* x, cc_unit* y, size_t count, const struct ccec_term* terms) {
	struct {
		struct field field;
		struct point tables[CCEC_MAX_TERMS][TABLE_SIZE];
		struct point sum, picked;
		element inverse;
	} w;
	struct field* const f = &w.field;
	const cc_size n = ccec_cp_n(cp);
	if (n > MAX_UNITS || count > CCEC_MAX_TERMS)
		return CCERR_PARAMETER;

	cc_unit plain_one[n];
	ccn_zero(n, plain_one);
	plain_one[0] = 1;

	f->n = n;
	dbn_mont_init(&f->mont, n, ccec_cp_p(cp), f->storage);
	mul(f, f->one, plain_one, f->mont.rr);
	mul(f, f->b, ccec_cp_b(cp), f->mont.rr);

	// table[i] = i * P
	for (size_t t = 0; t < count; ++t) {
		struct point* const table = w.tables[t];
		cc_clear(sizeof table[0], &table[0]);
		ccn_set(n, table[0].y, f->one);
		mul(f, table[1].x, terms[t].x, f->mont.rr);
		mul(f, table[1].y, terms[t].y, f->mont.rr);
		ccn_set(n, table[1].z, f->one);
		for (unsigned i = 2; i < TABLE_SIZE; ++i)
			add_points(f, &table[i], &table[i - 1], &table[1]);
	}

	cc_clear(sizeof w.sum, &w.sum);
	ccn_set(n, w.sum.y, f->one);
	for (size_t bit = n * CCN_UNIT_BITS; bit > 0;) {
		bit -= WINDOW_BITS;
		for (unsigned i = 0; i < WINDOW_BITS; ++i)
			double_point(f, &w.sum);
		for (size_t t = 0; t < count; ++t) {
			const cc_unit digit = terms[t].k[bit / CCN_UNIT_BITS] >> (bit % CCN_UNIT_BITS) & (TABLE_SIZE - 1);
			read_table(n, &w.picked, w.tables[t], digit);
			add_points(f, &w.sum, &w.sum, &w.picked);
		}
	}

	int status = CCERR_PARAMETER;
	if (!dbn_is_zero(n, w.sum.z)) {
		// 1 / z = z^(p - 2); out of the Montgomery form first, and the product with it leaves the form for x and y
		cc_unit exponent[n];
		ccn_sub1(n, exponent, ccec_cp_p(cp), 2);
		mul(f, w.sum.z, w.sum.z, plain_one);
		status = dbn_modexp(n, w.inverse, w.sum.z, n, exponent, ccec_cp_p(cp)) == 0 ? CCERR_OK : CCERR_MEMORY;
		mul(f, x, w.sum.x, w.inverse);
		mul(f, y, w.sum.y, w.inverse);
	}
	cc_clear(sizeof w, &w);
	return status;
}
