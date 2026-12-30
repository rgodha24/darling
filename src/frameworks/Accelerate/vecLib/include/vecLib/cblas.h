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

/*
 * The C interface to BLAS. ACCELERATE_NEW_LAPACK selects that of macOS 13.3 (see lapack_types.h).
 */
#ifndef CBLAS_H
#define CBLAS_H

#ifdef ACCELERATE_NEW_LAPACK
#include "blas_new.h"
#define __CBLAS_INT __LAPACK_int
#define __CBLAS_ALIAS(name) __LAPACK_ALIAS(name)
#else
#define __CBLAS_INT int
#define __CBLAS_ALIAS(name)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CBLAS_ENUM_DEFINED_H
#define CBLAS_ENUM_DEFINED_H
typedef enum CBLAS_ORDER { CblasRowMajor = 101, CblasColMajor = 102 } CBLAS_ORDER;
typedef enum CBLAS_TRANSPOSE { CblasNoTrans = 111, CblasTrans = 112, CblasConjTrans = 113, AtlasConj = 114 } CBLAS_TRANSPOSE;
typedef enum CBLAS_UPLO { CblasUpper = 121, CblasLower = 122 } CBLAS_UPLO;
typedef enum CBLAS_DIAG { CblasNonUnit = 131, CblasUnit = 132 } CBLAS_DIAG;
typedef enum CBLAS_SIDE { CblasLeft = 141, CblasRight = 142 } CBLAS_SIDE;
#endif

#ifndef CBLAS_INDEX
#ifdef ACCELERATE_NEW_LAPACK
#define CBLAS_INDEX __LAPACK_int
#else
#define CBLAS_INDEX int
#endif
#endif

void cblas_caxpy(const __CBLAS_INT n, const void *alpha, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_caxpy);
void cblas_ccopy(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_ccopy);
void cblas_cdotc_sub(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, const void *y, const __CBLAS_INT incy, void *ret) __CBLAS_ALIAS(cblas_cdotc_sub);
void cblas_cdotu_sub(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, const void *y, const __CBLAS_INT incy, void *ret) __CBLAS_ALIAS(cblas_cdotu_sub);
void cblas_cgbmv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE TransA, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT KL, const __CBLAS_INT KU, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_cgbmv);
void cblas_cgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_cgemm);
void cblas_cgemv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE trans, const __CBLAS_INT m, const __CBLAS_INT n, const void *alpha, const void *a, const __CBLAS_INT lda, const void *x, const __CBLAS_INT incx, const void *beta, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_cgemv);
void cblas_cgerc(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_cgerc);
void cblas_cgeru(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_cgeru);
void cblas_chbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_chbmv);
void cblas_chemm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_chemm);
void cblas_chemv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_chemv);
void cblas_cher(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const void *X, const __CBLAS_INT incX, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_cher);
void cblas_cher2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_cher2);
void cblas_cher2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const float beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_cher2k);
void cblas_cherk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const float alpha, const void *A, const __CBLAS_INT lda, const float beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_cherk);
void cblas_chpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *Ap, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_chpmv);
void cblas_chpr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const void *X, const __CBLAS_INT incX, void *A) __CBLAS_ALIAS(cblas_chpr);
void cblas_chpr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *Ap) __CBLAS_ALIAS(cblas_chpr2);
void cblas_crotg(void *a, void *b, float *c, void *s) __CBLAS_ALIAS(cblas_crotg);
void cblas_cscal(const __CBLAS_INT N, const void *alpha, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_cscal);
void cblas_csrot(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incY, const float c, const float s) __CBLAS_ALIAS(cblas_csrot);
void cblas_csscal(const __CBLAS_INT N, const float alpha, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_csscal);
void cblas_cswap(const __CBLAS_INT n, void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_cswap);
void cblas_csymm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_csymm);
void cblas_csyr2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_csyr2k);
void cblas_csyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_csyrk);
void cblas_ctbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctbmv);
void cblas_ctbsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctbsv);
void cblas_ctpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *Ap, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctpmv);
void cblas_ctpsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *Ap, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctpsv);
void cblas_ctrmm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, void *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_ctrmm);
void cblas_ctrmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctrmv);
void cblas_ctrsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, void *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_ctrsm);
void cblas_ctrsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ctrsv);
double cblas_dasum(const __CBLAS_INT n, const double *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_dasum);
void cblas_daxpy(const __CBLAS_INT n, const double alpha, const double *x, const __CBLAS_INT incx, double *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_daxpy);
void cblas_dcopy(const __CBLAS_INT n, const double *x, const __CBLAS_INT incx, double *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_dcopy);
double cblas_ddot(const __CBLAS_INT n, const double *x, const __CBLAS_INT incx, const double *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_ddot);
void cblas_dgbmv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE TransA, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT KL, const __CBLAS_INT KU, const double alpha, const double *A, const __CBLAS_INT lda, const double *X, const __CBLAS_INT incX, const double beta, double *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_dgbmv);
void cblas_dgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT K, const double alpha, const double *A, const __CBLAS_INT lda, const double *B, const __CBLAS_INT ldb, const double beta, double *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_dgemm);
void cblas_dgemv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE trans, const __CBLAS_INT m, const __CBLAS_INT n, const double alpha, const double *a, const __CBLAS_INT lda, const double *x, const __CBLAS_INT incx, const double beta, double *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_dgemv);
void cblas_dger(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const double alpha, const double *X, const __CBLAS_INT incX, const double *Y, const __CBLAS_INT incY, double *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_dger);
double cblas_dnrm2(const __CBLAS_INT N, const double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dnrm2);
void cblas_drot(const __CBLAS_INT N, double *X, const __CBLAS_INT incX, double *Y, const __CBLAS_INT incY, const double c, const double s) __CBLAS_ALIAS(cblas_drot);
void cblas_drotg(double *a, double *b, double *c, double *s) __CBLAS_ALIAS(cblas_drotg);
void cblas_drotm(const __CBLAS_INT N, double *X, const __CBLAS_INT incX, double *Y, const __CBLAS_INT incY, const double *P) __CBLAS_ALIAS(cblas_drotm);
void cblas_drotmg(double *d1, double *d2, double *b1, const double b2, double *P) __CBLAS_ALIAS(cblas_drotmg);
void cblas_dsbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const __CBLAS_INT K, const double alpha, const double *A, const __CBLAS_INT lda, const double *X, const __CBLAS_INT incX, const double beta, double *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_dsbmv);
void cblas_dscal(const __CBLAS_INT N, const double alpha, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dscal);
double cblas_dsdot(const __CBLAS_INT n, const float *x, const __CBLAS_INT incx, const float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_dsdot);
void cblas_dspmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *Ap, const double *X, const __CBLAS_INT incX, const double beta, double *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_dspmv);
void cblas_dspr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *X, const __CBLAS_INT incX, double *Ap) __CBLAS_ALIAS(cblas_dspr);
void cblas_dspr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *X, const __CBLAS_INT incX, const double *Y, const __CBLAS_INT incY, double *A) __CBLAS_ALIAS(cblas_dspr2);
void cblas_dswap(const __CBLAS_INT n, double *x, const __CBLAS_INT incx, double *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_dswap);
void cblas_dsymm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const double alpha, const double *A, const __CBLAS_INT lda, const double *B, const __CBLAS_INT ldb, const double beta, double *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_dsymm);
void cblas_dsymv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *A, const __CBLAS_INT lda, const double *X, const __CBLAS_INT incX, const double beta, double *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_dsymv);
void cblas_dsyr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *X, const __CBLAS_INT incX, double *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_dsyr);
void cblas_dsyr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const double *X, const __CBLAS_INT incX, const double *Y, const __CBLAS_INT incY, double *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_dsyr2);
void cblas_dsyr2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const double alpha, const double *A, const __CBLAS_INT lda, const double *B, const __CBLAS_INT ldb, const double beta, double *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_dsyr2k);
void cblas_dsyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const double alpha, const double *A, const __CBLAS_INT lda, const double beta, double *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_dsyrk);
void cblas_dtbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const double *A, const __CBLAS_INT lda, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtbmv);
void cblas_dtbsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const double *A, const __CBLAS_INT lda, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtbsv);
void cblas_dtpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const double *Ap, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtpmv);
void cblas_dtpsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const double *Ap, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtpsv);
void cblas_dtrmm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const double alpha, const double *A, const __CBLAS_INT lda, double *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_dtrmm);
void cblas_dtrmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const double *A, const __CBLAS_INT lda, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtrmv);
void cblas_dtrsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const double alpha, const double *A, const __CBLAS_INT lda, double *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_dtrsm);
void cblas_dtrsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const double *A, const __CBLAS_INT lda, double *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dtrsv);
double cblas_dzasum(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_dzasum);
double cblas_dznrm2(const __CBLAS_INT N, const void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_dznrm2);
CBLAS_INDEX cblas_icamax(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_icamax);
CBLAS_INDEX cblas_idamax(const __CBLAS_INT n, const double *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_idamax);
CBLAS_INDEX cblas_isamax(const __CBLAS_INT n, const float *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_isamax);
CBLAS_INDEX cblas_izamax(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_izamax);
float cblas_sasum(const __CBLAS_INT n, const float *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_sasum);
void cblas_saxpy(const __CBLAS_INT n, const float alpha, const float *x, const __CBLAS_INT incx, float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_saxpy);
float cblas_scasum(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx) __CBLAS_ALIAS(cblas_scasum);
float cblas_scnrm2(const __CBLAS_INT N, const void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_scnrm2);
void cblas_scopy(const __CBLAS_INT n, const float *x, const __CBLAS_INT incx, float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_scopy);
float cblas_sdot(const __CBLAS_INT n, const float *x, const __CBLAS_INT incx, const float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_sdot);
float cblas_sdsdot(const __CBLAS_INT n, const float alpha, const float *x, const __CBLAS_INT incx, const float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_sdsdot);
void cblas_sgbmv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE TransA, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT KL, const __CBLAS_INT KU, const float alpha, const float *A, const __CBLAS_INT lda, const float *X, const __CBLAS_INT incX, const float beta, float *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_sgbmv);
void cblas_sgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT K, const float alpha, const float *A, const __CBLAS_INT lda, const float *B, const __CBLAS_INT ldb, const float beta, float *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_sgemm);
void cblas_sgemv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE trans, const __CBLAS_INT m, const __CBLAS_INT n, const float alpha, const float *a, const __CBLAS_INT lda, const float *x, const __CBLAS_INT incx, const float beta, float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_sgemv);
void cblas_sger(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const float alpha, const float *X, const __CBLAS_INT incX, const float *Y, const __CBLAS_INT incY, float *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_sger);
float cblas_snrm2(const __CBLAS_INT N, const float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_snrm2);
void cblas_srot(const __CBLAS_INT N, float *X, const __CBLAS_INT incX, float *Y, const __CBLAS_INT incY, const float c, const float s) __CBLAS_ALIAS(cblas_srot);
void cblas_srotg(float *a, float *b, float *c, float *s) __CBLAS_ALIAS(cblas_srotg);
void cblas_srotm(const __CBLAS_INT N, float *X, const __CBLAS_INT incX, float *Y, const __CBLAS_INT incY, const float *P) __CBLAS_ALIAS(cblas_srotm);
void cblas_srotmg(float *d1, float *d2, float *b1, const float b2, float *P) __CBLAS_ALIAS(cblas_srotmg);
void cblas_ssbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const __CBLAS_INT K, const float alpha, const float *A, const __CBLAS_INT lda, const float *X, const __CBLAS_INT incX, const float beta, float *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_ssbmv);
void cblas_sscal(const __CBLAS_INT N, const float alpha, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_sscal);
void cblas_sspmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const float *Ap, const float *X, const __CBLAS_INT incX, const float beta, float *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_sspmv);
void cblas_sspr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const float *X, const __CBLAS_INT incX, float *Ap) __CBLAS_ALIAS(cblas_sspr);
void cblas_sspr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const float *X, const __CBLAS_INT incX, const float *Y, const __CBLAS_INT incY, float *A) __CBLAS_ALIAS(cblas_sspr2);
void cblas_sswap(const __CBLAS_INT n, float *x, const __CBLAS_INT incx, float *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_sswap);
void cblas_ssymm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const float alpha, const float *A, const __CBLAS_INT lda, const float *B, const __CBLAS_INT ldb, const float beta, float *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_ssymm);
void cblas_ssymv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const float *A, const __CBLAS_INT lda, const float *X, const __CBLAS_INT incX, const float beta, float *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_ssymv);
void cblas_ssyr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const float alpha, const float *X, const __CBLAS_INT incX, float *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_ssyr);
void cblas_ssyr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo,const __CBLAS_INT N, const float alpha, const float *X, const __CBLAS_INT incX, const float *Y, const __CBLAS_INT incY, float *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_ssyr2);
void cblas_ssyr2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const float alpha, const float *A, const __CBLAS_INT lda, const float *B, const __CBLAS_INT ldb, const float beta, float *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_ssyr2k);
void cblas_ssyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const float alpha, const float *A, const __CBLAS_INT lda, const float beta, float *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_ssyrk);
void cblas_stbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const float *A, const __CBLAS_INT lda, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_stbmv);
void cblas_stbsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const float *A, const __CBLAS_INT lda, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_stbsv);
void cblas_stpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const float *Ap, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_stpmv);
void cblas_stpsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const float *Ap, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_stpsv);
void cblas_strmm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const float alpha, const float *A, const __CBLAS_INT lda, float *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_strmm);
void cblas_strmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const float *A, const __CBLAS_INT lda, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_strmv);
void cblas_strsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const float alpha, const float *A, const __CBLAS_INT lda, float *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_strsm);
void cblas_strsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const float *A, const __CBLAS_INT lda, float *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_strsv);
void cblas_xerbla(__CBLAS_INT p, const char *rout, const char *form, ...) __CBLAS_ALIAS(cblas_xerbla);
void cblas_zaxpy(const __CBLAS_INT n, const void *alpha, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_zaxpy);
void cblas_zcopy(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_zcopy);
void cblas_zdotc_sub(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, const void *y, const __CBLAS_INT incy, void *ret) __CBLAS_ALIAS(cblas_zdotc_sub);
void cblas_zdotu_sub(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, const void *y, const __CBLAS_INT incy, void *ret) __CBLAS_ALIAS(cblas_zdotu_sub);
void cblas_zdrot(const __CBLAS_INT n, const void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incY, const double c, const double s) __CBLAS_ALIAS(cblas_zdrot);
void cblas_zdscal(const __CBLAS_INT N, const double alpha, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_zdscal);
void cblas_zgbmv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE TransA, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT KL, const __CBLAS_INT KU, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_zgbmv);
void cblas_zgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const __CBLAS_INT M, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zgemm);
void cblas_zgemv(const enum CBLAS_ORDER order, const enum CBLAS_TRANSPOSE trans, const __CBLAS_INT m, const __CBLAS_INT n, const void *alpha, const void *a, const __CBLAS_INT lda, const void *x, const __CBLAS_INT incx, const void *beta, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_zgemv);
void cblas_zgerc(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_zgerc);
void cblas_zgeru(const enum CBLAS_ORDER order, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_zgeru);
void cblas_zhbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_zhbmv);
void cblas_zhemm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zhemm);
void cblas_zhemv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_zhemv);
void cblas_zher(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const void *X, const __CBLAS_INT incX, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_zher);
void cblas_zher2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *A, const __CBLAS_INT lda) __CBLAS_ALIAS(cblas_zher2);
void cblas_zher2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const double beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zher2k);
void cblas_zherk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const double alpha, const void *A, const __CBLAS_INT lda, const double beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zherk);
void cblas_zhpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *Ap, const void *X, const __CBLAS_INT incX, const void *beta, void *Y, const __CBLAS_INT incY) __CBLAS_ALIAS(cblas_zhpmv);
void cblas_zhpr(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const double alpha, const void *X,const __CBLAS_INT incX, void *A) __CBLAS_ALIAS(cblas_zhpr);
void cblas_zhpr2(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const __CBLAS_INT N, const void *alpha, const void *X, const __CBLAS_INT incX, const void *Y, const __CBLAS_INT incY, void *Ap) __CBLAS_ALIAS(cblas_zhpr2);
void cblas_zrotg(void *a, void *b, double *c, void *s) __CBLAS_ALIAS(cblas_zrotg);
void cblas_zscal(const __CBLAS_INT N, const void *alpha, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_zscal);
void cblas_zswap(const __CBLAS_INT n, void *x, const __CBLAS_INT incx, void *y, const __CBLAS_INT incy) __CBLAS_ALIAS(cblas_zswap);
void cblas_zsymm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zsymm);
void cblas_zsyr2k(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *B, const __CBLAS_INT ldb, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zsyr2k);
void cblas_zsyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE Trans, const __CBLAS_INT N, const __CBLAS_INT K, const void *alpha, const void *A, const __CBLAS_INT lda, const void *beta, void *C, const __CBLAS_INT ldc) __CBLAS_ALIAS(cblas_zsyrk);
void cblas_ztbmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztbmv);
void cblas_ztbsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const __CBLAS_INT K, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztbsv);
void cblas_ztpmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *Ap, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztpmv);
void cblas_ztpsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *Ap, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztpsv);
void cblas_ztrmm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, void *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_ztrmm);
void cblas_ztrmv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztrmv);
void cblas_ztrsm(const enum CBLAS_ORDER Order, const enum CBLAS_SIDE Side, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT M, const __CBLAS_INT N, const void *alpha, const void *A, const __CBLAS_INT lda, void *B, const __CBLAS_INT ldb) __CBLAS_ALIAS(cblas_ztrsm);
void cblas_ztrsv(const enum CBLAS_ORDER order, const enum CBLAS_UPLO Uplo, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_DIAG Diag, const __CBLAS_INT N, const void *A, const __CBLAS_INT lda, void *X, const __CBLAS_INT incX) __CBLAS_ALIAS(cblas_ztrsv);

void catlas_saxpby(const int N, const float alpha, const float *X, const int incX, const float beta, float *Y, const int incY);
void catlas_sset(const int N, const float alpha, float *X, const int incX);
void catlas_daxpby(const int N, const double alpha, const double *X, const int incX, const double beta, double *Y, const int incY);
void catlas_dset(const int N, const double alpha, double *X, const int incX);
void catlas_caxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y, const int incY);
void catlas_cset(const int N, const void *alpha, void *X, const int incX);
void catlas_zaxpby(const int N, const void *alpha, const void *X, const int incX, const void *beta, void *Y, const int incY);
void catlas_zset(const int N, const void *alpha, void *X, const int incX);
void appleblas_sgeadd(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const int M, const int N, const float alpha, const float *A, const int lda, const float beta, const float *B, const int ldb, float *C, const int ldc);
void appleblas_dgeadd(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB, const int M, const int N, const double alpha, const double *A, const int lda, const double beta, const double *B, const int ldb, double *C, const int ldc);

#undef __CBLAS_ALIAS
#undef __CBLAS_INT

#ifdef __cplusplus
}
#endif

#endif
