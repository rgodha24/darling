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
 * The REAL functions of the classic BLAS interface. It has the calling convention of f2c, where a REAL function returns a double;
 * the $NEWLAPACK functions return a float. The other spellings of these names are linker aliases (see netlib.cmake).
 */

#define NEWLAPACK(name) __asm__("_" #name "$NEWLAPACK")

float sasum(const int *n, const float *x, const int *incx) NEWLAPACK(sasum);
float scasum(const int *n, const void *x, const int *incx) NEWLAPACK(scasum);
float scnrm2(const int *n, const void *x, const int *incx) NEWLAPACK(scnrm2);
float snrm2(const int *n, const float *x, const int *incx) NEWLAPACK(snrm2);
float sdot(const int *n, const float *x, const int *incx, const float *y, const int *incy) NEWLAPACK(sdot);
float sdsdot(const int *n, const float *b, const float *x, const int *incx, const float *y, const int *incy) NEWLAPACK(sdsdot);

double sasum_(const int *n, const float *x, const int *incx)
{
	return sasum(n, x, incx);
}

double scasum_(const int *n, const void *x, const int *incx)
{
	return scasum(n, x, incx);
}

double scnrm2_(const int *n, const void *x, const int *incx)
{
	return scnrm2(n, x, incx);
}

double snrm2_(const int *n, const float *x, const int *incx)
{
	return snrm2(n, x, incx);
}

double sdot_(const int *n, const float *x, const int *incx, const float *y, const int *incy)
{
	return sdot(n, x, incx, y, incy);
}

double sdsdot_(const int *n, const float *b, const float *x, const int *incx, const float *y, const int *incy)
{
	return sdsdot(n, b, x, incx, y, incy);
}
