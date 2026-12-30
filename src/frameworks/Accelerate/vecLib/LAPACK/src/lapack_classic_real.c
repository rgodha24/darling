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
 * The REAL functions of the classic LAPACK interface. It has the calling convention of f2c, where a REAL function returns a double;
 * the $NEWLAPACK functions return a float. The other spellings of these names are linker aliases (see netlib.cmake).
 */

#define NEWLAPACK(name) __asm__("_" #name "$NEWLAPACK")

float cla_gbrcond_c(char *trans, int *n, int *kl, int *ku, void *ab, int *ldab, void *afb, int *ldafb, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork) NEWLAPACK(cla_gbrcond_c);
float cla_gbrcond_x(char *trans, int *n, int *kl, int *ku, void *ab, int *ldab, void *afb, int *ldafb, int *ipiv, void *x, int *info, void *work, float *rwork) NEWLAPACK(cla_gbrcond_x);
float cla_gbrpvgrw(int *n, int *kl, int *ku, int *ncols, void *ab, int *ldab, void *afb, int *ldafb) NEWLAPACK(cla_gbrpvgrw);
float cla_gercond_c(char *trans, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork) NEWLAPACK(cla_gercond_c);
float cla_gercond_x(char *trans, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork) NEWLAPACK(cla_gercond_x);
float cla_gerpvgrw(int *n, int *ncols, void *a, int *lda, void *af, int *ldaf) NEWLAPACK(cla_gerpvgrw);
float cla_hercond_c(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork) NEWLAPACK(cla_hercond_c);
float cla_hercond_x(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork) NEWLAPACK(cla_hercond_x);
float cla_herpvgrw(char *uplo, int *n, int *info, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *work) NEWLAPACK(cla_herpvgrw);
float cla_porcond_c(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, float *c, int *capply, int *info, void *work, float *rwork) NEWLAPACK(cla_porcond_c);
float cla_porcond_x(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, void *x, int *info, void *work, float *rwork) NEWLAPACK(cla_porcond_x);
float cla_porpvgrw(char *uplo, int *ncols, void *a, int *lda, void *af, int *ldaf, float *work) NEWLAPACK(cla_porpvgrw);
float cla_syrcond_c(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork) NEWLAPACK(cla_syrcond_c);
float cla_syrcond_x(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork) NEWLAPACK(cla_syrcond_x);
float cla_syrpvgrw(char *uplo, int *n, int *info, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *work) NEWLAPACK(cla_syrpvgrw);
float clangb(char *norm, int *n, int *kl, int *ku, void *ab, int *ldab, float *work) NEWLAPACK(clangb);
float clange(char *norm, int *m, int *n, void *a, int *lda, float *work) NEWLAPACK(clange);
float clangt(char *norm, int *n, void *dl, void *d, void *du) NEWLAPACK(clangt);
float clanhb(char *norm, char *uplo, int *n, int *k, void *ab, int *ldab, float *work) NEWLAPACK(clanhb);
float clanhe(char *norm, char *uplo, int *n, void *a, int *lda, float *work) NEWLAPACK(clanhe);
float clanhf(char *norm, char *transr, char *uplo, int *n, void *a, float *work) NEWLAPACK(clanhf);
float clanhp(char *norm, char *uplo, int *n, void *ap, float *work) NEWLAPACK(clanhp);
float clanhs(char *norm, int *n, void *a, int *lda, float *work) NEWLAPACK(clanhs);
float clanht(char *norm, int *n, float *d, void *e) NEWLAPACK(clanht);
float clansb(char *norm, char *uplo, int *n, int *k, void *ab, int *ldab, float *work) NEWLAPACK(clansb);
float clansp(char *norm, char *uplo, int *n, void *ap, float *work) NEWLAPACK(clansp);
float clansy(char *norm, char *uplo, int *n, void *a, int *lda, float *work) NEWLAPACK(clansy);
float clantb(char *norm, char *uplo, char *diag, int *n, int *k, void *ab, int *ldab, float *work) NEWLAPACK(clantb);
float clantp(char *norm, char *uplo, char *diag, int *n, void *ap, float *work) NEWLAPACK(clantp);
float clantr(char *norm, char *uplo, char *diag, int *m, int *n, void *a, int *lda, float *work) NEWLAPACK(clantr);
float scsum1(int *n, void *cx, int *incx) NEWLAPACK(scsum1);
float sla_gbrcond(char *trans, int *n, int *kl, int *ku, float *ab, int *ldab, float *afb, int *ldafb, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork) NEWLAPACK(sla_gbrcond);
float sla_gbrpvgrw(int *n, int *kl, int *ku, int *ncols, float *ab, int *ldab, float *afb, int *ldafb) NEWLAPACK(sla_gbrpvgrw);
float sla_gercond(char *trans, int *n, float *a, int *lda, float *af, int *ldaf, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork) NEWLAPACK(sla_gercond);
float sla_gerpvgrw(int *n, int *ncols, float *a, int *lda, float *af, int *ldaf) NEWLAPACK(sla_gerpvgrw);
float sla_porcond(char *uplo, int *n, float *a, int *lda, float *af, int *ldaf, int *cmode, float *c, int *info, float *work, int *iwork) NEWLAPACK(sla_porcond);
float sla_porpvgrw(char *uplo, int *ncols, float *a, int *lda, float *af, int *ldaf, float *work) NEWLAPACK(sla_porpvgrw);
float sla_syrcond(char *uplo, int *n, float *a, int *lda, float *af, int *ldaf, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork) NEWLAPACK(sla_syrcond);
float sla_syrpvgrw(char *uplo, int *n, int *info, float *a, int *lda, float *af, int *ldaf, int *ipiv, float *work) NEWLAPACK(sla_syrpvgrw);
float slamc3(float *a, float *b) NEWLAPACK(slamc3);
float slamch(char *cmach) NEWLAPACK(slamch);
float slangb(char *norm, int *n, int *kl, int *ku, float *ab, int *ldab, float *work) NEWLAPACK(slangb);
float slange(char *norm, int *m, int *n, float *a, int *lda, float *work) NEWLAPACK(slange);
float slangt(char *norm, int *n, float *dl, float *d, float *du) NEWLAPACK(slangt);
float slanhs(char *norm, int *n, float *a, int *lda, float *work) NEWLAPACK(slanhs);
float slansb(char *norm, char *uplo, int *n, int *k, float *ab, int *ldab, float *work) NEWLAPACK(slansb);
float slansf(char *norm, char *transr, char *uplo, int *n, float *a, float *work) NEWLAPACK(slansf);
float slansp(char *norm, char *uplo, int *n, float *ap, float *work) NEWLAPACK(slansp);
float slanst(char *norm, int *n, float *d, float *e) NEWLAPACK(slanst);
float slansy(char *norm, char *uplo, int *n, float *a, int *lda, float *work) NEWLAPACK(slansy);
float slantb(char *norm, char *uplo, char *diag, int *n, int *k, float *ab, int *ldab, float *work) NEWLAPACK(slantb);
float slantp(char *norm, char *uplo, char *diag, int *n, float *ap, float *work) NEWLAPACK(slantp);
float slantr(char *norm, char *uplo, char *diag, int *m, int *n, float *a, int *lda, float *work) NEWLAPACK(slantr);
float slapy2(float *x, float *y) NEWLAPACK(slapy2);
float slapy3(float *x, float *y, float *z) NEWLAPACK(slapy3);
float slarmm(float *anorm, float *bnorm, float *cnorm) NEWLAPACK(slarmm);

double cla_gbrcond_c_(char *trans, int *n, int *kl, int *ku, void *ab, int *ldab, void *afb, int *ldafb, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork)
{
	return cla_gbrcond_c(trans, n, kl, ku, ab, ldab, afb, ldafb, ipiv, c, capply, info, work, rwork);
}

double cla_gbrcond_x_(char *trans, int *n, int *kl, int *ku, void *ab, int *ldab, void *afb, int *ldafb, int *ipiv, void *x, int *info, void *work, float *rwork)
{
	return cla_gbrcond_x(trans, n, kl, ku, ab, ldab, afb, ldafb, ipiv, x, info, work, rwork);
}

double cla_gbrpvgrw_(int *n, int *kl, int *ku, int *ncols, void *ab, int *ldab, void *afb, int *ldafb)
{
	return cla_gbrpvgrw(n, kl, ku, ncols, ab, ldab, afb, ldafb);
}

double cla_gercond_c_(char *trans, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork)
{
	return cla_gercond_c(trans, n, a, lda, af, ldaf, ipiv, c, capply, info, work, rwork);
}

double cla_gercond_x_(char *trans, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork)
{
	return cla_gercond_x(trans, n, a, lda, af, ldaf, ipiv, x, info, work, rwork);
}

double cla_gerpvgrw_(int *n, int *ncols, void *a, int *lda, void *af, int *ldaf)
{
	return cla_gerpvgrw(n, ncols, a, lda, af, ldaf);
}

double cla_hercond_c_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork)
{
	return cla_hercond_c(uplo, n, a, lda, af, ldaf, ipiv, c, capply, info, work, rwork);
}

double cla_hercond_x_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork)
{
	return cla_hercond_x(uplo, n, a, lda, af, ldaf, ipiv, x, info, work, rwork);
}

double cla_herpvgrw_(char *uplo, int *n, int *info, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *work)
{
	return cla_herpvgrw(uplo, n, info, a, lda, af, ldaf, ipiv, work);
}

double cla_porcond_c_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, float *c, int *capply, int *info, void *work, float *rwork)
{
	return cla_porcond_c(uplo, n, a, lda, af, ldaf, c, capply, info, work, rwork);
}

double cla_porcond_x_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, void *x, int *info, void *work, float *rwork)
{
	return cla_porcond_x(uplo, n, a, lda, af, ldaf, x, info, work, rwork);
}

double cla_porpvgrw_(char *uplo, int *ncols, void *a, int *lda, void *af, int *ldaf, float *work)
{
	return cla_porpvgrw(uplo, ncols, a, lda, af, ldaf, work);
}

double cla_syrcond_c_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *c, int *capply, int *info, void *work, float *rwork)
{
	return cla_syrcond_c(uplo, n, a, lda, af, ldaf, ipiv, c, capply, info, work, rwork);
}

double cla_syrcond_x_(char *uplo, int *n, void *a, int *lda, void *af, int *ldaf, int *ipiv, void *x, int *info, void *work, float *rwork)
{
	return cla_syrcond_x(uplo, n, a, lda, af, ldaf, ipiv, x, info, work, rwork);
}

double cla_syrpvgrw_(char *uplo, int *n, int *info, void *a, int *lda, void *af, int *ldaf, int *ipiv, float *work)
{
	return cla_syrpvgrw(uplo, n, info, a, lda, af, ldaf, ipiv, work);
}

double clangb_(char *norm, int *n, int *kl, int *ku, void *ab, int *ldab, float *work)
{
	return clangb(norm, n, kl, ku, ab, ldab, work);
}

double clange_(char *norm, int *m, int *n, void *a, int *lda, float *work)
{
	return clange(norm, m, n, a, lda, work);
}

double clangt_(char *norm, int *n, void *dl, void *d, void *du)
{
	return clangt(norm, n, dl, d, du);
}

double clanhb_(char *norm, char *uplo, int *n, int *k, void *ab, int *ldab, float *work)
{
	return clanhb(norm, uplo, n, k, ab, ldab, work);
}

double clanhe_(char *norm, char *uplo, int *n, void *a, int *lda, float *work)
{
	return clanhe(norm, uplo, n, a, lda, work);
}

double clanhf_(char *norm, char *transr, char *uplo, int *n, void *a, float *work)
{
	return clanhf(norm, transr, uplo, n, a, work);
}

double clanhp_(char *norm, char *uplo, int *n, void *ap, float *work)
{
	return clanhp(norm, uplo, n, ap, work);
}

double clanhs_(char *norm, int *n, void *a, int *lda, float *work)
{
	return clanhs(norm, n, a, lda, work);
}

double clanht_(char *norm, int *n, float *d, void *e)
{
	return clanht(norm, n, d, e);
}

double clansb_(char *norm, char *uplo, int *n, int *k, void *ab, int *ldab, float *work)
{
	return clansb(norm, uplo, n, k, ab, ldab, work);
}

double clansp_(char *norm, char *uplo, int *n, void *ap, float *work)
{
	return clansp(norm, uplo, n, ap, work);
}

double clansy_(char *norm, char *uplo, int *n, void *a, int *lda, float *work)
{
	return clansy(norm, uplo, n, a, lda, work);
}

double clantb_(char *norm, char *uplo, char *diag, int *n, int *k, void *ab, int *ldab, float *work)
{
	return clantb(norm, uplo, diag, n, k, ab, ldab, work);
}

double clantp_(char *norm, char *uplo, char *diag, int *n, void *ap, float *work)
{
	return clantp(norm, uplo, diag, n, ap, work);
}

double clantr_(char *norm, char *uplo, char *diag, int *m, int *n, void *a, int *lda, float *work)
{
	return clantr(norm, uplo, diag, m, n, a, lda, work);
}

double scsum1_(int *n, void *cx, int *incx)
{
	return scsum1(n, cx, incx);
}

double sla_gbrcond_(char *trans, int *n, int *kl, int *ku, float *ab, int *ldab, float *afb, int *ldafb, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork)
{
	return sla_gbrcond(trans, n, kl, ku, ab, ldab, afb, ldafb, ipiv, cmode, c, info, work, iwork);
}

double sla_gbrpvgrw_(int *n, int *kl, int *ku, int *ncols, float *ab, int *ldab, float *afb, int *ldafb)
{
	return sla_gbrpvgrw(n, kl, ku, ncols, ab, ldab, afb, ldafb);
}

double sla_gercond_(char *trans, int *n, float *a, int *lda, float *af, int *ldaf, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork)
{
	return sla_gercond(trans, n, a, lda, af, ldaf, ipiv, cmode, c, info, work, iwork);
}

double sla_gerpvgrw_(int *n, int *ncols, float *a, int *lda, float *af, int *ldaf)
{
	return sla_gerpvgrw(n, ncols, a, lda, af, ldaf);
}

double sla_porcond_(char *uplo, int *n, float *a, int *lda, float *af, int *ldaf, int *cmode, float *c, int *info, float *work, int *iwork)
{
	return sla_porcond(uplo, n, a, lda, af, ldaf, cmode, c, info, work, iwork);
}

double sla_porpvgrw_(char *uplo, int *ncols, float *a, int *lda, float *af, int *ldaf, float *work)
{
	return sla_porpvgrw(uplo, ncols, a, lda, af, ldaf, work);
}

double sla_syrcond_(char *uplo, int *n, float *a, int *lda, float *af, int *ldaf, int *ipiv, int *cmode, float *c, int *info, float *work, int *iwork)
{
	return sla_syrcond(uplo, n, a, lda, af, ldaf, ipiv, cmode, c, info, work, iwork);
}

double sla_syrpvgrw_(char *uplo, int *n, int *info, float *a, int *lda, float *af, int *ldaf, int *ipiv, float *work)
{
	return sla_syrpvgrw(uplo, n, info, a, lda, af, ldaf, ipiv, work);
}

double slamc3_(float *a, float *b)
{
	return slamc3(a, b);
}

double slamch_(char *cmach)
{
	return slamch(cmach);
}

double slangb_(char *norm, int *n, int *kl, int *ku, float *ab, int *ldab, float *work)
{
	return slangb(norm, n, kl, ku, ab, ldab, work);
}

double slange_(char *norm, int *m, int *n, float *a, int *lda, float *work)
{
	return slange(norm, m, n, a, lda, work);
}

double slangt_(char *norm, int *n, float *dl, float *d, float *du)
{
	return slangt(norm, n, dl, d, du);
}

double slanhs_(char *norm, int *n, float *a, int *lda, float *work)
{
	return slanhs(norm, n, a, lda, work);
}

double slansb_(char *norm, char *uplo, int *n, int *k, float *ab, int *ldab, float *work)
{
	return slansb(norm, uplo, n, k, ab, ldab, work);
}

double slansf_(char *norm, char *transr, char *uplo, int *n, float *a, float *work)
{
	return slansf(norm, transr, uplo, n, a, work);
}

double slansp_(char *norm, char *uplo, int *n, float *ap, float *work)
{
	return slansp(norm, uplo, n, ap, work);
}

double slanst_(char *norm, int *n, float *d, float *e)
{
	return slanst(norm, n, d, e);
}

double slansy_(char *norm, char *uplo, int *n, float *a, int *lda, float *work)
{
	return slansy(norm, uplo, n, a, lda, work);
}

double slantb_(char *norm, char *uplo, char *diag, int *n, int *k, float *ab, int *ldab, float *work)
{
	return slantb(norm, uplo, diag, n, k, ab, ldab, work);
}

double slantp_(char *norm, char *uplo, char *diag, int *n, float *ap, float *work)
{
	return slantp(norm, uplo, diag, n, ap, work);
}

double slantr_(char *norm, char *uplo, char *diag, int *m, int *n, float *a, int *lda, float *work)
{
	return slantr(norm, uplo, diag, m, n, a, lda, work);
}

double slapy2_(float *x, float *y)
{
	return slapy2(x, y);
}

double slapy3_(float *x, float *y, float *z)
{
	return slapy3(x, y, z);
}

double slarmm_(float *anorm, float *bnorm, float *cnorm)
{
	return slarmm(anorm, bnorm, cnorm);
}
