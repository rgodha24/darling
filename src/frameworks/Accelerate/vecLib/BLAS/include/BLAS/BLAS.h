/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/


#ifndef _BLAS_H_
#define _BLAS_H_

#ifndef CBLAS_ENUM_DEFINED_H
#define CBLAS_ENUM_DEFINED_H
enum CBLAS_ORDER { CblasRowMajor = 101, CblasColMajor = 102 };
enum CBLAS_TRANSPOSE { CblasNoTrans = 111, CblasTrans = 112, CblasConjTrans = 113, AtlasConj = 114 };
enum CBLAS_UPLO { CblasUpper = 121, CblasLower = 122 };
enum CBLAS_DIAG { CblasNonUnit = 131, CblasUnit = 132 };
enum CBLAS_SIDE { CblasLeft = 141, CblasRight = 142 };
#endif

void* APL_dgemm(void);
void* APL_dgemm_LU(void);
void* APL_dgemm_QR(void);
void* APL_dtrsm(void);
void* APL_sgemm(void);
void* APL_sgemm_LU(void);
void* APL_sgemm_QR(void);
void* APL_strsm(void);
void* APPLE_NTHREADS(void);
void* ATLU_DestroyThreadMemory(void);
void* SetBLASParamErrorProc(void);
void cblas_daxpy(const int N, const double alpha, const double* X, const int incX, double* Y, const int incY);
double cblas_ddot(const int N, const double* X, const int incX, const double* Y, const int incY);
void cblas_dgemm(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA, const enum CBLAS_TRANSPOSE TransB,
                 const int M, const int N, const int K, const double alpha, const double* A, const int lda,
                 const double* B, const int ldb, const double beta, double* C, const int ldc);
void* cblas_errprn(void);
void cblas_sgemv(const enum CBLAS_ORDER Order, const enum CBLAS_TRANSPOSE TransA,
                 const int M, const int N, const float alpha, const float* A,
                 const int lda, const float* X, const int incX, const float beta,
                 float* Y, const int incY);
void cblas_ssyrk(const enum CBLAS_ORDER Order, const enum CBLAS_UPLO Uplo,
                 const enum CBLAS_TRANSPOSE Trans, const int N, const int K,
                 const float alpha, const float* A, const int lda, const float beta,
                 float* C, const int ldc);
void* dgeCopy(void);
void* dgePack_A_NoTran(void);
void* dgePack_A_Tran(void);
void* dgePack_B_NoTran(void);
void* dgePack_B_Tran(void);
void* dgeSetZero(void);
void* double_general_add(void);
void* double_general_add_scalar(void);
void* double_general_elementwise_product(void);
void* double_general_permute_cols(void);
void* double_general_permute_rows(void);
void* double_general_product_scalar(void);
void* double_general_splat(void);
void* double_general_sub_scalar(void);
void* double_general_transpose(void);
void* double_inner_product_scalar(void);
void* double_outer_product_scalar(void);
void* dtrCopyLower(void);
void* dtrSetZeroLower(void);
void* float_general_add(void);
void* float_general_add_scalar(void);
void* float_general_elementwise_product(void);
void* float_general_permute_cols(void);
void* float_general_permute_rows(void);
void* float_general_product_scalar(void);
void* float_general_splat(void);
void* float_general_sub_scalar(void);
void* float_general_transpose(void);
void* float_inner_product_scalar(void);
void* float_outer_product_scalar(void);
void* getHardwareInfo(void);
void* sgeCopy(void);
void* sgePack_A_NoTran(void);
void* sgePack_A_Tran(void);
void* sgePack_B_NoTran(void);
void* sgePack_B_Tran(void);
void* sgeSetZero(void);
void* strCopyLower(void);
void* strSetZeroLower(void);

#endif
