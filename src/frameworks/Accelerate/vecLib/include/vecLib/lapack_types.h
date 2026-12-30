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

#ifndef _VECLIB_LAPACK_TYPES_H_
#define _VECLIB_LAPACK_TYPES_H_

/*
 * With ACCELERATE_NEW_LAPACK the names of BLAS and LAPACK stand for the interface of macOS 13.3, and with ACCELERATE_LAPACK_ILP64 as
 * well for its form with 64-bit integers.
 */
#ifndef __LAPACK_types_defined
#define __LAPACK_types_defined

#if defined(ACCELERATE_LAPACK_ILP64) && !defined(__LP64__)
#error "ACCELERATE_LAPACK_ILP64 needs a 64-bit target"
#endif

#ifdef ACCELERATE_LAPACK_ILP64
typedef long __LAPACK_int;
#define __LAPACK_ALIAS(name) __asm__("_" #name "$NEWLAPACK$ILP64")
#else
typedef int __LAPACK_int;
#define __LAPACK_ALIAS(name) __asm__("_" #name "$NEWLAPACK")
#endif
typedef __LAPACK_int __LAPACK_bool;

#ifdef __cplusplus
#include <complex>
typedef std::complex<float> __LAPACK_float_complex;
typedef std::complex<double> __LAPACK_double_complex;
#else
typedef _Complex float __LAPACK_float_complex;
typedef _Complex double __LAPACK_double_complex;
#endif

#endif

#endif
