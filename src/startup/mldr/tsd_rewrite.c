/*
This file is part of Darling.

Copyright (C) 2026 Lubos Dolezel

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

#include "tsd_rewrite.h"

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

// Whether `insn` can begin what check_pair() looks for.
static inline bool candidate(uint32_t insn)
{
	return (insn & MLDR_A64_MRS_TPIDR_ANY_MASK) == MLDR_A64_MRS_TPIDR_ANY_VAL || insn == MLDR_A64_SVC_DARWIN;
}

static inline bool check_pair(uint32_t first, uint32_t second, bool scan_tsd,
	uint8_t* kind_out, uint32_t* reg_out)
{
	uint32_t reg;
	if (first == MLDR_A64_SVC_DARWIN)
	{
		*kind_out = MLDR_THREAD_REG_SVC;
		*reg_out = 0;
		return true;
	}
	if (scan_tsd && mldr_tsd_read_pair(first, second, &reg))
	{
		*kind_out = MLDR_THREAD_REG_TSD;
		*reg_out = reg;
		return true;
	}
	if (scan_tsd && mldr_tsd_is_read(first, &reg))
	{
		*kind_out = MLDR_THREAD_REG_TSD_LONE;
		*reg_out = reg;
		return true;
	}
	if (mldr_cpu_read_pair(first, second, &reg))
	{
		*kind_out = MLDR_THREAD_REG_CPU;
		*reg_out = reg;
		return true;
	}
	return false;
}

size_t mldr_thread_reg_scan_chunk(const uint32_t* insns, size_t count, size_t base_index,
	bool has_prev, uint32_t prev_insn, bool scan_tsd, mldr_thread_reg_hit_fn on_hit, void* ctx)
{
	size_t hits = 0;
	size_t i = 0;

	if (count == 0)
		return 0;

	if (has_prev && candidate(prev_insn))
	{
		uint8_t kind = 0;
		uint32_t reg = 0;
		if (check_pair(prev_insn, insns[0], scan_tsd, &kind, &reg))
		{
			hits++;
			if (on_hit != NULL && !on_hit(base_index - 1, kind, reg, ctx))
				return hits;
			i = kind == MLDR_THREAD_REG_TSD || kind == MLDR_THREAD_REG_CPU;
		}
	}

#if defined(__aarch64__)
	// Scan 16 instructions (64 bytes) per iteration for either MRS Xt, TPIDR_EL0
	// or MRS Xt, TPIDRRO_EL0, and for SVC #0x80. When a match exists, validate each hit in [i..i+15]
	// against its trailing word (guaranteed in-bounds since i + 16 < count).
	if (count > 16)
	{
		const uint32x4_t vmask = vdupq_n_u32(MLDR_A64_MRS_TPIDR_ANY_MASK);
		const uint32x4_t vtarget = vdupq_n_u32(MLDR_A64_MRS_TPIDR_ANY_VAL);
		const uint32x4_t vsvc = vdupq_n_u32(MLDR_A64_SVC_DARWIN);

		while (i + 16 < count)
		{
			uint32x4_t w0 = vld1q_u32(insns + i);
			uint32x4_t w1 = vld1q_u32(insns + i + 4);
			uint32x4_t w2 = vld1q_u32(insns + i + 8);
			uint32x4_t w3 = vld1q_u32(insns + i + 12);

			uint32x4_t m0 = vorrq_u32(vceqq_u32(vandq_u32(w0, vmask), vtarget), vceqq_u32(w0, vsvc));
			uint32x4_t m1 = vorrq_u32(vceqq_u32(vandq_u32(w1, vmask), vtarget), vceqq_u32(w1, vsvc));
			uint32x4_t m2 = vorrq_u32(vceqq_u32(vandq_u32(w2, vmask), vtarget), vceqq_u32(w2, vsvc));
			uint32x4_t m3 = vorrq_u32(vceqq_u32(vandq_u32(w3, vmask), vtarget), vceqq_u32(w3, vsvc));

			uint32x4_t any = vorrq_u32(vorrq_u32(m0, m1), vorrq_u32(m2, m3));
			if (__builtin_expect(vmaxvq_u32(any) == 0, 1))
			{
				i += 16;
				continue;
			}

			size_t block_end = i + 16;
			size_t j = i;
			for (; j < block_end; j++)
			{
				if (!candidate(insns[j]))
					continue;
				uint8_t kind = 0;
				uint32_t reg = 0;
				if (check_pair(insns[j], insns[j + 1], scan_tsd, &kind, &reg))
				{
					hits++;
					if (on_hit != NULL && !on_hit(base_index + j, kind, reg, ctx))
						return hits;
					j += kind == MLDR_THREAD_REG_TSD || kind == MLDR_THREAD_REG_CPU;
				}
			}
			i = (j > block_end) ? j : block_end;
		}
	}
#endif

	for (; i + 1 < count; i++)
	{
		if (!candidate(insns[i]))
			continue;
		uint8_t kind = 0;
		uint32_t reg = 0;
		if (check_pair(insns[i], insns[i + 1], scan_tsd, &kind, &reg))
		{
			hits++;
			if (on_hit != NULL && !on_hit(base_index + i, kind, reg, ctx))
				return hits;
			i += kind == MLDR_THREAD_REG_TSD || kind == MLDR_THREAD_REG_CPU;
		}
	}

	return hits;
}
