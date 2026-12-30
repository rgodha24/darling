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


#ifndef _LAPACK_H_
#define _LAPACK_H_

void* CLARFP(void);
void* CLARFP_(void);
void* DLAMC1(void);
void* DLAMC1_(void);
void* DLAMC2(void);
void* DLAMC2_(void);
void* DLAMC4(void);
void* DLAMC4_(void);
void* DLAMC5(void);
void* DLAMC5_(void);
void* DLARFP(void);
void* DLARFP_(void);
void* DLASD9(void);
void* DLASD9_(void);
void* SLAMC1(void);
void* SLAMC1_(void);
void* SLAMC2(void);
void* SLAMC2_(void);
void* SLAMC4(void);
void* SLAMC4_(void);
void* SLAMC5(void);
void* SLAMC5_(void);
void* SLARFP(void);
void* SLARFP_(void);
void* SLASD9(void);
void* SLASD9_(void);
void* SMAXLOC(void);
void* SMAXLOC_(void);
void* ZLARFP(void);
void* ZLARFP_(void);
void* clarfp(void);
void* clarfp_(void);
void dgels(const char *trans, const int *m, const int *n, const int *nrhs, double *a, const int *lda, double *b, const int *ldb, double *work, const int *lwork, int *info);
void dgels_(const char *trans, const int *m, const int *n, const int *nrhs, double *a, const int *lda, double *b, const int *ldb, double *work, const int *lwork, int *info);
void dgesvd(const char *jobu, const char *jobvt, const int *m, const int *n, double *a, const int *lda, double *s, double *u, const int *ldu, double *vt, const int *ldvt, double *work, const int *lwork, int *info);
void dgesvd_(const char *jobu, const char *jobvt, const int *m, const int *n, double *a, const int *lda, double *s, double *u, const int *ldu, double *vt, const int *ldvt, double *work, const int *lwork, int *info);
void dgetrf(const int *m, const int *n, double *a, const int *lda, int *ipiv, int *info);
void dgetrf_(const int *m, const int *n, double *a, const int *lda, int *ipiv, int *info);
void dgetri(const int *n, double *a, const int *lda, const int *ipiv, double *work, const int *lwork, int *info);
void dgetri_(const int *n, double *a, const int *lda, const int *ipiv, double *work, const int *lwork, int *info);
void dgtsv(const int *n, const int *nrhs, double *dl, double *d, double *du, double *b, const int *ldb, int *info);
void dgtsv_(const int *n, const int *nrhs, double *dl, double *d, double *du, double *b, const int *ldb, int *info);
void* dlamc1(void);
void* dlamc1_(void);
void* dlamc2(void);
void* dlamc2_(void);
void* dlamc4(void);
void* dlamc4_(void);
void* dlamc5(void);
void* dlamc5_(void);
void* dlarfp(void);
void* dlarfp_(void);
void* dlasd9(void);
void* dlasd9_(void);
void dsysv(const char *uplo, const int *n, const int *nrhs, double *a, const int *lda, int *ipiv, double *b, const int *ldb, double *work, const int *lwork, int *info);
void dsysv_(const char *uplo, const int *n, const int *nrhs, double *a, const int *lda, int *ipiv, double *b, const int *ldb, double *work, const int *lwork, int *info);
void* slamc1(void);
void* slamc1_(void);
void* slamc2(void);
void* slamc2_(void);
void* slamc4(void);
void* slamc4_(void);
void* slamc5(void);
void* slamc5_(void);
void* slarfp(void);
void* slarfp_(void);
void* slasd9(void);
void* slasd9_(void);
void* smaxloc(void);
void* smaxloc_(void);
void sposv(const char *uplo, const int *n, const int *nrhs, float *a, const int *lda, float *b, const int *ldb, int *info);
void sposv_(const char *uplo, const int *n, const int *nrhs, float *a, const int *lda, float *b, const int *ldb, int *info);
void ssyev(const char *jobz, const char *uplo, const int *n, float *a, const int *lda, float *w, float *work, const int *lwork, int *info);
void ssyev_(const char *jobz, const char *uplo, const int *n, float *a, const int *lda, float *w, float *work, const int *lwork, int *info);
void* zlarfp(void);
void* zlarfp_(void);

#endif
