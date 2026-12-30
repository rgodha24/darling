/*
 * Copyright (c) 2016 Lubos Dolezel
 *
 * This file is part of Darling CoreCrypto.
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <corecrypto/cc_priv.h>
#include <corecrypto/ccdigest.h>
#include <corecrypto/ccmd2.h>
#include <string.h>

// Taken from RFC1319
static const unsigned char md2_s[256] = {
		41, 46, 67, 201, 162, 216, 124, 1, 61, 54, 84, 161, 236, 240, 6,
		19, 98, 167, 5, 243, 192, 199, 115, 140, 152, 147, 43, 217, 188,
		76, 130, 202, 30, 155, 87, 60, 253, 212, 224, 22, 103, 66, 111, 24,
		138, 23, 229, 18, 190, 78, 196, 214, 218, 158, 222, 73, 160, 251,
		245, 142, 187, 47, 238, 122, 169, 104, 121, 145, 21, 178, 7, 63,
		148, 194, 16, 137, 11, 34, 95, 33, 128, 127, 93, 154, 90, 144, 50,
		39, 53, 62, 204, 231, 191, 247, 151, 3, 255, 25, 48, 179, 72, 165,
		181, 209, 215, 94, 146, 42, 172, 86, 170, 198, 79, 184, 56, 210,
		150, 164, 125, 182, 118, 252, 107, 226, 156, 116, 4, 241, 69, 157,
		112, 89, 100, 113, 135, 32, 134, 91, 207, 101, 230, 45, 168, 2, 27,
		96, 37, 173, 174, 176, 185, 246, 28, 70, 97, 105, 52, 64, 126, 15,
		85, 71, 163, 35, 221, 81, 175, 58, 195, 92, 249, 206, 186, 197,
		234, 38, 44, 83, 13, 110, 133, 40, 132, 9, 211, 223, 205, 244, 65,
		129, 77, 82, 106, 220, 55, 200, 108, 193, 171, 250, 36, 225, 123,
		8, 12, 189, 177, 74, 120, 136, 149, 139, 227, 99, 232, 109, 233,
		203, 213, 254, 59, 0, 29, 57, 242, 239, 183, 14, 102, 88, 208, 228,
		166, 119, 114, 248, 235, 117, 75, 10, 49, 68, 80, 180, 143, 237,
		31, 26, 219, 153, 141, 51, 159, 17, 131, 20
};

/*
 * RFC 1319: X (48 bytes; its first 16 are the digest) and then the checksum. CommonCrypto's CC_MD2_* functions keep the
 * two in CC_MD2_CTX, and take them from these places.
 */
#define MD2_CHECKSUM 48

static const uint8_t md2_initial_state[CCMD2_STATE_SIZE]; // all zeroes

static void md2_block(uint8_t *x, const uint8_t *block)
{
	uint8_t *checksum = x + MD2_CHECKSUM;
	uint8_t last = checksum[15];

	for (int i = 0; i < 16; i++)
	{
		x[16 + i] = block[i];
		x[32 + i] = block[i] ^ x[i];
		last = checksum[i] ^= md2_s[block[i] ^ last];
	}

	uint8_t t = 0;
	for (int round = 0; round < 18; round++)
	{
		for (int k = 0; k < 48; k++)
			t = x[k] ^= md2_s[t];
		t += round;
	}
}

static void md2_compress(ccdigest_state_t state, size_t nblocks, const void *in)
{
	const uint8_t *block = in;

	for (; nblocks > 0; nblocks--, block += CCMD2_BLOCK_SIZE)
		md2_block(ccdigest_u8(state), block);
}

static void md2_final(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *out)
{
	uint8_t *x = ccdigest_u8(ccdigest_state(di, ctx)), *data = ccdigest_data(di, ctx), checksum[16];
	const size_t used = ccdigest_num(di, ctx);

	memset(data + used, (int)(CCMD2_BLOCK_SIZE - used), CCMD2_BLOCK_SIZE - used);
	md2_block(x, data);
	memcpy(checksum, x + MD2_CHECKSUM, sizeof checksum);
	md2_block(x, checksum);
	memcpy(out, x, CCMD2_OUTPUT_SIZE);
	ccdigest_num(di, ctx) = 0;
}

const struct ccdigest_info ccmd2_ltc_di = {
	.initial_state = md2_initial_state,
	.compress = md2_compress,
	.final = md2_final,
	.output_size = CCMD2_OUTPUT_SIZE,
	.state_size = CCMD2_STATE_SIZE,
	.block_size = CCMD2_BLOCK_SIZE,
	.oid = CC_DIGEST_OID_MD2,
	.oid_size = 10,
};
