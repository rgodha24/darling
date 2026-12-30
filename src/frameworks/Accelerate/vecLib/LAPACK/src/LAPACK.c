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


#include <LAPACK/LAPACK.h>
#include <stdlib.h>
#include <stdio.h>

static int verbose = 0;

__attribute__((constructor))
static void initme(void) {
    verbose = getenv("STUB_VERBOSE") != NULL;
}

void* CLARFP(void)
{
    if (verbose) puts("STUB: CLARFP called");
    return NULL;
}

void* CLARFP_(void)
{
    if (verbose) puts("STUB: CLARFP_ called");
    return NULL;
}

void* DLAMC1(void)
{
    if (verbose) puts("STUB: DLAMC1 called");
    return NULL;
}

void* DLAMC1_(void)
{
    if (verbose) puts("STUB: DLAMC1_ called");
    return NULL;
}

void* DLAMC2(void)
{
    if (verbose) puts("STUB: DLAMC2 called");
    return NULL;
}

void* DLAMC2_(void)
{
    if (verbose) puts("STUB: DLAMC2_ called");
    return NULL;
}

void* DLAMC4(void)
{
    if (verbose) puts("STUB: DLAMC4 called");
    return NULL;
}

void* DLAMC4_(void)
{
    if (verbose) puts("STUB: DLAMC4_ called");
    return NULL;
}

void* DLAMC5(void)
{
    if (verbose) puts("STUB: DLAMC5 called");
    return NULL;
}

void* DLAMC5_(void)
{
    if (verbose) puts("STUB: DLAMC5_ called");
    return NULL;
}

void* DLARFP(void)
{
    if (verbose) puts("STUB: DLARFP called");
    return NULL;
}

void* DLARFP_(void)
{
    if (verbose) puts("STUB: DLARFP_ called");
    return NULL;
}

void* DLASD9(void)
{
    if (verbose) puts("STUB: DLASD9 called");
    return NULL;
}

void* DLASD9_(void)
{
    if (verbose) puts("STUB: DLASD9_ called");
    return NULL;
}

void* SLAMC1(void)
{
    if (verbose) puts("STUB: SLAMC1 called");
    return NULL;
}

void* SLAMC1_(void)
{
    if (verbose) puts("STUB: SLAMC1_ called");
    return NULL;
}

void* SLAMC2(void)
{
    if (verbose) puts("STUB: SLAMC2 called");
    return NULL;
}

void* SLAMC2_(void)
{
    if (verbose) puts("STUB: SLAMC2_ called");
    return NULL;
}

void* SLAMC4(void)
{
    if (verbose) puts("STUB: SLAMC4 called");
    return NULL;
}

void* SLAMC4_(void)
{
    if (verbose) puts("STUB: SLAMC4_ called");
    return NULL;
}

void* SLAMC5(void)
{
    if (verbose) puts("STUB: SLAMC5 called");
    return NULL;
}

void* SLAMC5_(void)
{
    if (verbose) puts("STUB: SLAMC5_ called");
    return NULL;
}

void* SLARFP(void)
{
    if (verbose) puts("STUB: SLARFP called");
    return NULL;
}

void* SLARFP_(void)
{
    if (verbose) puts("STUB: SLARFP_ called");
    return NULL;
}

void* SLASD9(void)
{
    if (verbose) puts("STUB: SLASD9 called");
    return NULL;
}

void* SLASD9_(void)
{
    if (verbose) puts("STUB: SLASD9_ called");
    return NULL;
}

void* SMAXLOC(void)
{
    if (verbose) puts("STUB: SMAXLOC called");
    return NULL;
}

void* SMAXLOC_(void)
{
    if (verbose) puts("STUB: SMAXLOC_ called");
    return NULL;
}

void* ZLARFP(void)
{
    if (verbose) puts("STUB: ZLARFP called");
    return NULL;
}

void* ZLARFP_(void)
{
    if (verbose) puts("STUB: ZLARFP_ called");
    return NULL;
}

void* clarfp(void)
{
    if (verbose) puts("STUB: clarfp called");
    return NULL;
}

void* clarfp_(void)
{
    if (verbose) puts("STUB: clarfp_ called");
    return NULL;
}

void* dlamc1(void)
{
    if (verbose) puts("STUB: dlamc1 called");
    return NULL;
}

void* dlamc1_(void)
{
    if (verbose) puts("STUB: dlamc1_ called");
    return NULL;
}

void* dlamc2(void)
{
    if (verbose) puts("STUB: dlamc2 called");
    return NULL;
}

void* dlamc2_(void)
{
    if (verbose) puts("STUB: dlamc2_ called");
    return NULL;
}

void* dlamc4(void)
{
    if (verbose) puts("STUB: dlamc4 called");
    return NULL;
}

void* dlamc4_(void)
{
    if (verbose) puts("STUB: dlamc4_ called");
    return NULL;
}

void* dlamc5(void)
{
    if (verbose) puts("STUB: dlamc5 called");
    return NULL;
}

void* dlamc5_(void)
{
    if (verbose) puts("STUB: dlamc5_ called");
    return NULL;
}

void* dlarfp(void)
{
    if (verbose) puts("STUB: dlarfp called");
    return NULL;
}

void* dlarfp_(void)
{
    if (verbose) puts("STUB: dlarfp_ called");
    return NULL;
}

void* dlasd9(void)
{
    if (verbose) puts("STUB: dlasd9 called");
    return NULL;
}

void* dlasd9_(void)
{
    if (verbose) puts("STUB: dlasd9_ called");
    return NULL;
}

void* slamc1(void)
{
    if (verbose) puts("STUB: slamc1 called");
    return NULL;
}

void* slamc1_(void)
{
    if (verbose) puts("STUB: slamc1_ called");
    return NULL;
}

void* slamc2(void)
{
    if (verbose) puts("STUB: slamc2 called");
    return NULL;
}

void* slamc2_(void)
{
    if (verbose) puts("STUB: slamc2_ called");
    return NULL;
}

void* slamc4(void)
{
    if (verbose) puts("STUB: slamc4 called");
    return NULL;
}

void* slamc4_(void)
{
    if (verbose) puts("STUB: slamc4_ called");
    return NULL;
}

void* slamc5(void)
{
    if (verbose) puts("STUB: slamc5 called");
    return NULL;
}

void* slamc5_(void)
{
    if (verbose) puts("STUB: slamc5_ called");
    return NULL;
}

void* slarfp(void)
{
    if (verbose) puts("STUB: slarfp called");
    return NULL;
}

void* slarfp_(void)
{
    if (verbose) puts("STUB: slarfp_ called");
    return NULL;
}

void* slasd9(void)
{
    if (verbose) puts("STUB: slasd9 called");
    return NULL;
}

void* slasd9_(void)
{
    if (verbose) puts("STUB: slasd9_ called");
    return NULL;
}

void* smaxloc(void)
{
    if (verbose) puts("STUB: smaxloc called");
    return NULL;
}

void* smaxloc_(void)
{
    if (verbose) puts("STUB: smaxloc_ called");
    return NULL;
}

void* zlarfp(void)
{
    if (verbose) puts("STUB: zlarfp called");
    return NULL;
}

void* zlarfp_(void)
{
    if (verbose) puts("STUB: zlarfp_ called");
    return NULL;
}
