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
 * The machine parameters of LAPACK: ?LAMCH, from the IEEE formats of float and double, and ?LAMC3. netlib.cmake compiles this file
 * for each integer size.
 */

#include <float.h>

// eps is the relative machine precision with rounding: half the distance between 1 and the next number. sfmin is the smallest number
// whose reciprocal does not overflow, which is the smallest normal number in IEEE formats.
#define LAMCH(name, type, EPSILON, MIN, MAX, DIG, MIN_EXP, MAX_EXP) \
	type name(const char *cmach) \
	{ \
		switch (*cmach & ~0x20) { \
			case 'E': return EPSILON / 2; \
			case 'S': return MIN; \
			case 'B': return FLT_RADIX; \
			case 'P': return EPSILON / 2 * FLT_RADIX; \
			case 'N': return DIG; \
			case 'R': return 1; \
			case 'M': return MIN_EXP; \
			case 'U': return MIN; \
			case 'L': return MAX_EXP; \
			case 'O': return MAX; \
		} \
		return 0; \
	}

LAMCH(slamch_, float, FLT_EPSILON, FLT_MIN, FLT_MAX, FLT_MANT_DIG, FLT_MIN_EXP, FLT_MAX_EXP)
LAMCH(dlamch_, double, DBL_EPSILON, DBL_MIN, DBL_MAX, DBL_MANT_DIG, DBL_MIN_EXP, DBL_MAX_EXP)

// The sum, rounded to the precision of the type
float slamc3_(const float *a, const float *b)
{
	volatile float sum = *a + *b;
	return sum;
}

double dlamc3_(const double *a, const double *b)
{
	volatile double sum = *a + *b;
	return sum;
}
