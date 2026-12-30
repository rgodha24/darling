/*
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * The functions that vecLib has in addition to the standard BLAS: catlas_?axpby (Y = alpha X + beta Y), catlas_?set (X = alpha) and
 * appleblas_?geadd (C = alpha op(A) + beta op(B)).
 */

#include <BLAS/BLAS.h>

#include <stdbool.h>
#include <stddef.h>

extern void cblas_xerbla(int position, const char *routine, const char *format, ...);

typedef struct { float re, im; } complex_float;
typedef struct { double re, im; } complex_double;

// A vector with a negative increment is stored backwards: its first element is the last one in memory.
static inline ptrdiff_t first_index(int n, int inc)
{
	return inc < 0 ? (ptrdiff_t)(1 - n) * inc : 0;
}

#define AXPBY_REAL(name, type) \
	void name(const int n, const type alpha, const type *x, const int incx, const type beta, type *y, const int incy) \
	{ \
		ptrdiff_t ix = first_index(n, incx), iy = first_index(n, incy); \
		for (int i = 0; i < n; i++, ix += incx, iy += incy) \
			y[iy] = beta == 0 ? alpha * x[ix] : alpha * x[ix] + beta * y[iy]; \
	}

#define AXPBY_COMPLEX(name, type) \
	void name(const int n, const void *alpha, const void *x, const int incx, const void *beta, void *y, const int incy) \
	{ \
		const type a = *(const type *)alpha, b = *(const type *)beta; \
		const type *source = x; \
		type *dest = y; \
		ptrdiff_t ix = first_index(n, incx), iy = first_index(n, incy); \
		for (int i = 0; i < n; i++, ix += incx, iy += incy) { \
			const type s = source[ix], d = dest[iy]; \
			type r = { a.re * s.re - a.im * s.im, a.re * s.im + a.im * s.re }; \
			if (b.re != 0 || b.im != 0) { \
				r.re += b.re * d.re - b.im * d.im; \
				r.im += b.re * d.im + b.im * d.re; \
			} \
			dest[iy] = r; \
		} \
	}

#define SET_REAL(name, type) \
	void name(const int n, const type alpha, type *x, const int incx) \
	{ \
		ptrdiff_t ix = first_index(n, incx); \
		for (int i = 0; i < n; i++, ix += incx) \
			x[ix] = alpha; \
	}

#define SET_COMPLEX(name, type) \
	void name(const int n, const void *alpha, void *x, const int incx) \
	{ \
		const type a = *(const type *)alpha; \
		ptrdiff_t ix = first_index(n, incx); \
		for (int i = 0; i < n; i++, ix += incx) \
			((type *)x)[ix] = a; \
	}

AXPBY_REAL(catlas_saxpby, float)
AXPBY_REAL(catlas_daxpby, double)
AXPBY_COMPLEX(catlas_caxpby, complex_float)
AXPBY_COMPLEX(catlas_zaxpby, complex_double)
SET_REAL(catlas_sset, float)
SET_REAL(catlas_dset, double)
SET_COMPLEX(catlas_cset, complex_float)
SET_COMPLEX(catlas_zset, complex_double)

// The position in the argument list of the first invalid argument of appleblas_?geadd, or 0.
static int invalid_geadd_argument(enum CBLAS_ORDER order, enum CBLAS_TRANSPOSE transa, enum CBLAS_TRANSPOSE transb,
	int m, int n, int lda, int ldb, int ldc)
{
	const bool col = order == CblasColMajor;
	const int stored = col ? m : n, transposed = col ? n : m;
	const int rows_a = transa == CblasNoTrans ? stored : transposed;
	const int rows_b = transb == CblasNoTrans ? stored : transposed;

	if (order != CblasRowMajor && order != CblasColMajor)
		return 1;
	if (transa != CblasNoTrans && transa != CblasTrans && transa != CblasConjTrans)
		return 2;
	if (transb != CblasNoTrans && transb != CblasTrans && transb != CblasConjTrans)
		return 3;
	if (m < 0)
		return 4;
	if (n < 0)
		return 5;
	if (lda < 1 || lda < rows_a)
		return 8;
	if (ldb < 1 || ldb < rows_b)
		return 11;
	if (ldc < 1 || ldc < stored)
		return 13;
	return 0;
}

#define GEADD(name, type) \
	void name(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE transa, const enum CBLAS_TRANSPOSE transb, \
		const int m, const int n, const type alpha, const type *a, const int lda, \
		const type beta, const type *b, const int ldb, type *c, const int ldc) \
	{ \
		const int invalid = invalid_geadd_argument(order, transa, transb, m, n, lda, ldb, ldc); \
		if (invalid) { \
			cblas_xerbla(invalid, #name, ""); \
			return; \
		} \
		/* j runs over the stored lines of C (its columns, or its rows in row-major order) */ \
		const ptrdiff_t lines = order == CblasColMajor ? n : m, length = order == CblasColMajor ? m : n; \
		const ptrdiff_t a_i = transa == CblasNoTrans ? 1 : lda, a_j = transa == CblasNoTrans ? lda : 1; \
		const ptrdiff_t b_i = transb == CblasNoTrans ? 1 : ldb, b_j = transb == CblasNoTrans ? ldb : 1; \
		for (ptrdiff_t j = 0; j < lines; j++) \
			for (ptrdiff_t i = 0; i < length; i++) \
				c[i + j * ldc] = alpha * a[i * a_i + j * a_j] + beta * b[i * b_i + j * b_j]; \
	}

GEADD(appleblas_sgeadd, float)
GEADD(appleblas_dgeadd, double)
