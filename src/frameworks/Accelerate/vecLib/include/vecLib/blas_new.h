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

/* Written by vecLib/tools/make-headers.py from the sources in src/external/openblas. */

#ifndef _VECLIB_BLAS_NEW_H_
#define _VECLIB_BLAS_NEW_H_

#include "lapack_types.h"

#ifdef __cplusplus
extern "C" {
#endif

void caxpy_(const __LAPACK_int *n, const __LAPACK_float_complex *ca, const __LAPACK_float_complex *cx, const __LAPACK_int *incx, __LAPACK_float_complex *cy, const __LAPACK_int *incy) __LAPACK_ALIAS(caxpy);
void ccopy_(const __LAPACK_int *n, const __LAPACK_float_complex *cx, const __LAPACK_int *incx, __LAPACK_float_complex *cy, const __LAPACK_int *incy) __LAPACK_ALIAS(ccopy);
void cdotc_(__LAPACK_float_complex *result, const __LAPACK_int *n, const float *cx, const __LAPACK_int *incx, const float *cy, const __LAPACK_int *incy) __LAPACK_ALIAS(cdotc);
void cdotu_(__LAPACK_float_complex *result, const __LAPACK_int *n, const float *cx, const __LAPACK_int *incx, const float *cy, const __LAPACK_int *incy) __LAPACK_ALIAS(cdotu);
void cgbmv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *kl, const __LAPACK_int *ku, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *beta, __LAPACK_float_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(cgbmv);
void cgemm_(const char *transa, const char *transb, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *b, const __LAPACK_int *ldb, const __LAPACK_float_complex *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(cgemm);
void cgemv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *beta, __LAPACK_float_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(cgemv);
void cgerc_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *y, const __LAPACK_int *incy, __LAPACK_float_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(cgerc);
void cgeru_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *y, const __LAPACK_int *incy, __LAPACK_float_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(cgeru);
void chbmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *beta, __LAPACK_float_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(chbmv);
void chemm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *b, const __LAPACK_int *ldb, const __LAPACK_float_complex *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(chemm);
void chemv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *beta, __LAPACK_float_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(chemv);
void cher_(const char *uplo, const __LAPACK_int *n, const float *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, __LAPACK_float_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(cher);
void cher2_(const char *uplo, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *y, const __LAPACK_int *incy, __LAPACK_float_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(cher2);
void cher2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *b, const __LAPACK_int *ldb, const float *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(cher2k);
void cherk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const float *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const float *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(cherk);
void chpmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *ap, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *beta, __LAPACK_float_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(chpmv);
void chpr_(const char *uplo, const __LAPACK_int *n, const float *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, __LAPACK_float_complex *ap) __LAPACK_ALIAS(chpr);
void chpr2_(const char *uplo, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *x, const __LAPACK_int *incx, const __LAPACK_float_complex *y, const __LAPACK_int *incy, __LAPACK_float_complex *ap) __LAPACK_ALIAS(chpr2);
void crotg_(const __LAPACK_float_complex *ca, const __LAPACK_float_complex *cb, float *c, __LAPACK_float_complex *s) __LAPACK_ALIAS(crotg);
void cscal_(const __LAPACK_int *n, const __LAPACK_float_complex *ca, __LAPACK_float_complex *cx, const __LAPACK_int *incx) __LAPACK_ALIAS(cscal);
void csrot_(const __LAPACK_int *n, __LAPACK_float_complex *cx, const __LAPACK_int *incx, __LAPACK_float_complex *cy, const __LAPACK_int *incy, const float *c, const float *s) __LAPACK_ALIAS(csrot);
void csscal_(const __LAPACK_int *n, const float *sa, __LAPACK_float_complex *cx, const __LAPACK_int *incx) __LAPACK_ALIAS(csscal);
void cswap_(const __LAPACK_int *n, __LAPACK_float_complex *cx, const __LAPACK_int *incx, __LAPACK_float_complex *cy, const __LAPACK_int *incy) __LAPACK_ALIAS(cswap);
void csymm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *b, const __LAPACK_int *ldb, const __LAPACK_float_complex *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(csymm);
void csyr2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *b, const __LAPACK_int *ldb, const __LAPACK_float_complex *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(csyr2k);
void csyrk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, const __LAPACK_float_complex *beta, __LAPACK_float_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(csyrk);
void ctbmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctbmv);
void ctbsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctbsv);
void ctpmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_float_complex *ap, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctpmv);
void ctpsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_float_complex *ap, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctpsv);
void ctrmm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(ctrmm);
void ctrmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctrmv);
void ctrsm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_float_complex *alpha, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(ctrsm);
void ctrsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_float_complex *a, const __LAPACK_int *lda, __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ctrsv);
double dasum_(const __LAPACK_int *n, const double *dx, const __LAPACK_int *incx) __LAPACK_ALIAS(dasum);
void daxpy_(const __LAPACK_int *n, const double *da, const double *dx, const __LAPACK_int *incx, double *dy, const __LAPACK_int *incy) __LAPACK_ALIAS(daxpy);
void dcopy_(const __LAPACK_int *n, const double *dx, const __LAPACK_int *incx, double *dy, const __LAPACK_int *incy) __LAPACK_ALIAS(dcopy);
double ddot_(const __LAPACK_int *n, const double *dx, const __LAPACK_int *incx, const double *dy, const __LAPACK_int *incy) __LAPACK_ALIAS(ddot);
void dgbmv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *kl, const __LAPACK_int *ku, const double *alpha, const double *a, const __LAPACK_int *lda, const double *x, const __LAPACK_int *incx, const double *beta, double *y, const __LAPACK_int *incy) __LAPACK_ALIAS(dgbmv);
void dgemm_(const char *transa, const char *transb, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *k, const double *alpha, const double *a, const __LAPACK_int *lda, const double *b, const __LAPACK_int *ldb, const double *beta, double *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(dgemm);
void dgemv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const double *alpha, const double *a, const __LAPACK_int *lda, const double *x, const __LAPACK_int *incx, const double *beta, double *y, const __LAPACK_int *incy) __LAPACK_ALIAS(dgemv);
void dger_(const __LAPACK_int *m, const __LAPACK_int *n, const double *alpha, const double *x, const __LAPACK_int *incx, const double *y, const __LAPACK_int *incy, double *a, const __LAPACK_int *lda) __LAPACK_ALIAS(dger);
double dnrm2_(const __LAPACK_int *n, const double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dnrm2);
void drot_(const __LAPACK_int *n, double *dx, const __LAPACK_int *incx, double *dy, const __LAPACK_int *incy, const double *c, const double *s) __LAPACK_ALIAS(drot);
void drotg_(const double *da, const double *db, double *c, double *s) __LAPACK_ALIAS(drotg);
void drotm_(const __LAPACK_int *n, double *dx, const __LAPACK_int *incx, double *dy, const __LAPACK_int *incy, const double *dparam) __LAPACK_ALIAS(drotm);
void drotmg_(double *dd1, double *dd2, double *dx1, const double *dy1, double *dparam) __LAPACK_ALIAS(drotmg);
void dsbmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_int *k, const double *alpha, const double *a, const __LAPACK_int *lda, const double *x, const __LAPACK_int *incx, const double *beta, double *y, const __LAPACK_int *incy) __LAPACK_ALIAS(dsbmv);
void dscal_(const __LAPACK_int *n, const double *da, double *dx, const __LAPACK_int *incx) __LAPACK_ALIAS(dscal);
double dsdot_(const __LAPACK_int *n, const float *sx, const __LAPACK_int *incx, const float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(dsdot);
void dspmv_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *ap, const double *x, const __LAPACK_int *incx, const double *beta, double *y, const __LAPACK_int *incy) __LAPACK_ALIAS(dspmv);
void dspr_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *x, const __LAPACK_int *incx, double *ap) __LAPACK_ALIAS(dspr);
void dspr2_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *x, const __LAPACK_int *incx, const double *y, const __LAPACK_int *incy, double *ap) __LAPACK_ALIAS(dspr2);
void dswap_(const __LAPACK_int *n, double *dx, const __LAPACK_int *incx, double *dy, const __LAPACK_int *incy) __LAPACK_ALIAS(dswap);
void dsymm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const double *alpha, const double *a, const __LAPACK_int *lda, const double *b, const __LAPACK_int *ldb, const double *beta, double *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(dsymm);
void dsymv_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *a, const __LAPACK_int *lda, const double *x, const __LAPACK_int *incx, const double *beta, double *y, const __LAPACK_int *incy) __LAPACK_ALIAS(dsymv);
void dsyr_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *x, const __LAPACK_int *incx, double *a, const __LAPACK_int *lda) __LAPACK_ALIAS(dsyr);
void dsyr2_(const char *uplo, const __LAPACK_int *n, const double *alpha, const double *x, const __LAPACK_int *incx, const double *y, const __LAPACK_int *incy, double *a, const __LAPACK_int *lda) __LAPACK_ALIAS(dsyr2);
void dsyr2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const double *alpha, const double *a, const __LAPACK_int *lda, const double *b, const __LAPACK_int *ldb, const double *beta, double *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(dsyr2k);
void dsyrk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const double *alpha, const double *a, const __LAPACK_int *lda, const double *beta, double *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(dsyrk);
void dtbmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const double *a, const __LAPACK_int *lda, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtbmv);
void dtbsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const double *a, const __LAPACK_int *lda, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtbsv);
void dtpmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const double *ap, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtpmv);
void dtpsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const double *ap, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtpsv);
void dtrmm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const double *alpha, const double *a, const __LAPACK_int *lda, double *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(dtrmm);
void dtrmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const double *a, const __LAPACK_int *lda, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtrmv);
void dtrsm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const double *alpha, const double *a, const __LAPACK_int *lda, double *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(dtrsm);
void dtrsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const double *a, const __LAPACK_int *lda, double *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dtrsv);
double dzasum_(const __LAPACK_int *n, __LAPACK_double_complex *zx, const __LAPACK_int *incx) __LAPACK_ALIAS(dzasum);
double dznrm2_(const __LAPACK_int *n, const __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(dznrm2);
__LAPACK_int icamax_(const __LAPACK_int *n, const __LAPACK_float_complex *cx, const __LAPACK_int *incx) __LAPACK_ALIAS(icamax);
__LAPACK_int idamax_(const __LAPACK_int *n, const double *dx, const __LAPACK_int *incx) __LAPACK_ALIAS(idamax);
__LAPACK_int isamax_(const __LAPACK_int *n, const float *sx, const __LAPACK_int *incx) __LAPACK_ALIAS(isamax);
__LAPACK_int izamax_(const __LAPACK_int *n, const __LAPACK_double_complex *zx, const __LAPACK_int *incx) __LAPACK_ALIAS(izamax);
float sasum_(const __LAPACK_int *n, const float *sx, const __LAPACK_int *incx) __LAPACK_ALIAS(sasum);
void saxpy_(const __LAPACK_int *n, const float *sa, const float *sx, const __LAPACK_int *incx, float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(saxpy);
float scasum_(const __LAPACK_int *n, __LAPACK_float_complex *cx, const __LAPACK_int *incx) __LAPACK_ALIAS(scasum);
float scnrm2_(const __LAPACK_int *n, const __LAPACK_float_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(scnrm2);
void scopy_(const __LAPACK_int *n, const float *sx, const __LAPACK_int *incx, float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(scopy);
float sdot_(const __LAPACK_int *n, const float *sx, const __LAPACK_int *incx, const float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(sdot);
float sdsdot_(const __LAPACK_int *n, const float *sb, const float *sx, const __LAPACK_int *incx, const float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(sdsdot);
void sgbmv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *kl, const __LAPACK_int *ku, const float *alpha, const float *a, const __LAPACK_int *lda, const float *x, const __LAPACK_int *incx, const float *beta, float *y, const __LAPACK_int *incy) __LAPACK_ALIAS(sgbmv);
void sgemm_(const char *transa, const char *transb, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *k, const float *alpha, const float *a, const __LAPACK_int *lda, const float *b, const __LAPACK_int *ldb, const float *beta, float *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(sgemm);
void sgemv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const float *alpha, const float *a, const __LAPACK_int *lda, const float *x, const __LAPACK_int *incx, const float *beta, float *y, const __LAPACK_int *incy) __LAPACK_ALIAS(sgemv);
void sger_(const __LAPACK_int *m, const __LAPACK_int *n, const float *alpha, const float *x, const __LAPACK_int *incx, const float *y, const __LAPACK_int *incy, float *a, const __LAPACK_int *lda) __LAPACK_ALIAS(sger);
float snrm2_(const __LAPACK_int *n, const float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(snrm2);
void srot_(const __LAPACK_int *n, float *sx, const __LAPACK_int *incx, float *sy, const __LAPACK_int *incy, const float *c, const float *s) __LAPACK_ALIAS(srot);
void srotg_(const float *sa, const float *sb, float *c, float *s) __LAPACK_ALIAS(srotg);
void srotm_(const __LAPACK_int *n, float *sx, const __LAPACK_int *incx, float *sy, const __LAPACK_int *incy, const float *sparam) __LAPACK_ALIAS(srotm);
void srotmg_(float *sd1, float *sd2, float *sx1, const float *sy1, float *sparam) __LAPACK_ALIAS(srotmg);
void ssbmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_int *k, const float *alpha, const float *a, const __LAPACK_int *lda, const float *x, const __LAPACK_int *incx, const float *beta, float *y, const __LAPACK_int *incy) __LAPACK_ALIAS(ssbmv);
void sscal_(const __LAPACK_int *n, const float *sa, float *sx, const __LAPACK_int *incx) __LAPACK_ALIAS(sscal);
void sspmv_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *ap, const float *x, const __LAPACK_int *incx, const float *beta, float *y, const __LAPACK_int *incy) __LAPACK_ALIAS(sspmv);
void sspr_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *x, const __LAPACK_int *incx, float *ap) __LAPACK_ALIAS(sspr);
void sspr2_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *x, const __LAPACK_int *incx, const float *y, const __LAPACK_int *incy, float *ap) __LAPACK_ALIAS(sspr2);
void sswap_(const __LAPACK_int *n, float *sx, const __LAPACK_int *incx, float *sy, const __LAPACK_int *incy) __LAPACK_ALIAS(sswap);
void ssymm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const float *alpha, const float *a, const __LAPACK_int *lda, const float *b, const __LAPACK_int *ldb, const float *beta, float *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(ssymm);
void ssymv_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *a, const __LAPACK_int *lda, const float *x, const __LAPACK_int *incx, const float *beta, float *y, const __LAPACK_int *incy) __LAPACK_ALIAS(ssymv);
void ssyr_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *x, const __LAPACK_int *incx, float *a, const __LAPACK_int *lda) __LAPACK_ALIAS(ssyr);
void ssyr2_(const char *uplo, const __LAPACK_int *n, const float *alpha, const float *x, const __LAPACK_int *incx, const float *y, const __LAPACK_int *incy, float *a, const __LAPACK_int *lda) __LAPACK_ALIAS(ssyr2);
void ssyr2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const float *alpha, const float *a, const __LAPACK_int *lda, const float *b, const __LAPACK_int *ldb, const float *beta, float *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(ssyr2k);
void ssyrk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const float *alpha, const float *a, const __LAPACK_int *lda, const float *beta, float *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(ssyrk);
void stbmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const float *a, const __LAPACK_int *lda, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(stbmv);
void stbsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const float *a, const __LAPACK_int *lda, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(stbsv);
void stpmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const float *ap, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(stpmv);
void stpsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const float *ap, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(stpsv);
void strmm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const float *alpha, const float *a, const __LAPACK_int *lda, float *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(strmm);
void strmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const float *a, const __LAPACK_int *lda, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(strmv);
void strsm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const float *alpha, const float *a, const __LAPACK_int *lda, float *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(strsm);
void strsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const float *a, const __LAPACK_int *lda, float *x, const __LAPACK_int *incx) __LAPACK_ALIAS(strsv);
void zaxpy_(const __LAPACK_int *n, const __LAPACK_double_complex *za, const __LAPACK_double_complex *zx, const __LAPACK_int *incx, __LAPACK_double_complex *zy, const __LAPACK_int *incy) __LAPACK_ALIAS(zaxpy);
void zcopy_(const __LAPACK_int *n, const __LAPACK_double_complex *zx, const __LAPACK_int *incx, __LAPACK_double_complex *zy, const __LAPACK_int *incy) __LAPACK_ALIAS(zcopy);
void zdotc_(__LAPACK_double_complex *result, const __LAPACK_int *n, const float *zx, const __LAPACK_int *incx, const float *zy, const __LAPACK_int *incy) __LAPACK_ALIAS(zdotc);
void zdotu_(__LAPACK_double_complex *result, const __LAPACK_int *n, const float *zx, const __LAPACK_int *incx, const float *zy, const __LAPACK_int *incy) __LAPACK_ALIAS(zdotu);
void zdrot_(const __LAPACK_int *n, __LAPACK_double_complex *cx, const __LAPACK_int *incx, __LAPACK_double_complex *cy, const __LAPACK_int *incy, const double *c, const double *s) __LAPACK_ALIAS(zdrot);
void zdscal_(const __LAPACK_int *n, const double *da, __LAPACK_double_complex *zx, const __LAPACK_int *incx) __LAPACK_ALIAS(zdscal);
void zgbmv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *kl, const __LAPACK_int *ku, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *beta, __LAPACK_double_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(zgbmv);
void zgemm_(const char *transa, const char *transb, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *b, const __LAPACK_int *ldb, const __LAPACK_double_complex *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zgemm);
void zgemv_(const char *trans, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *beta, __LAPACK_double_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(zgemv);
void zgerc_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *y, const __LAPACK_int *incy, __LAPACK_double_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(zgerc);
void zgeru_(const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *y, const __LAPACK_int *incy, __LAPACK_double_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(zgeru);
void zhbmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *beta, __LAPACK_double_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(zhbmv);
void zhemm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *b, const __LAPACK_int *ldb, const __LAPACK_double_complex *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zhemm);
void zhemv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *beta, __LAPACK_double_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(zhemv);
void zher_(const char *uplo, const __LAPACK_int *n, const double *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, __LAPACK_double_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(zher);
void zher2_(const char *uplo, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *y, const __LAPACK_int *incy, __LAPACK_double_complex *a, const __LAPACK_int *lda) __LAPACK_ALIAS(zher2);
void zher2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *b, const __LAPACK_int *ldb, const double *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zher2k);
void zherk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const double *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const double *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zherk);
void zhpmv_(const char *uplo, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *ap, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *beta, __LAPACK_double_complex *y, const __LAPACK_int *incy) __LAPACK_ALIAS(zhpmv);
void zhpr_(const char *uplo, const __LAPACK_int *n, const double *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, __LAPACK_double_complex *ap) __LAPACK_ALIAS(zhpr);
void zhpr2_(const char *uplo, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *x, const __LAPACK_int *incx, const __LAPACK_double_complex *y, const __LAPACK_int *incy, __LAPACK_double_complex *ap) __LAPACK_ALIAS(zhpr2);
void zrotg_(const __LAPACK_double_complex *ca, const __LAPACK_double_complex *cb, double *c, __LAPACK_double_complex *s) __LAPACK_ALIAS(zrotg);
void zscal_(const __LAPACK_int *n, const __LAPACK_double_complex *za, __LAPACK_double_complex *zx, const __LAPACK_int *incx) __LAPACK_ALIAS(zscal);
void zswap_(const __LAPACK_int *n, __LAPACK_double_complex *zx, const __LAPACK_int *incx, __LAPACK_double_complex *zy, const __LAPACK_int *incy) __LAPACK_ALIAS(zswap);
void zsymm_(const char *side, const char *uplo, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *b, const __LAPACK_int *ldb, const __LAPACK_double_complex *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zsymm);
void zsyr2k_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *b, const __LAPACK_int *ldb, const __LAPACK_double_complex *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zsyr2k);
void zsyrk_(const char *uplo, const char *trans, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, const __LAPACK_double_complex *beta, __LAPACK_double_complex *c, const __LAPACK_int *ldc) __LAPACK_ALIAS(zsyrk);
void ztbmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztbmv);
void ztbsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_int *k, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztbsv);
void ztpmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_double_complex *ap, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztpmv);
void ztpsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_double_complex *ap, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztpsv);
void ztrmm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(ztrmm);
void ztrmv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztrmv);
void ztrsm_(const char *side, const char *uplo, const char *transa, const char *diag, const __LAPACK_int *m, const __LAPACK_int *n, const __LAPACK_double_complex *alpha, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *b, const __LAPACK_int *ldb) __LAPACK_ALIAS(ztrsm);
void ztrsv_(const char *uplo, const char *trans, const char *diag, const __LAPACK_int *n, const __LAPACK_double_complex *a, const __LAPACK_int *lda, __LAPACK_double_complex *x, const __LAPACK_int *incx) __LAPACK_ALIAS(ztrsv);

#ifdef __cplusplus
}
#endif

#endif
