/* SPDX-License-Identifier: GPL-3.0-only */

// CMAC with a cipher of 16-byte blocks (NIST SP 800-38B).

#include <corecrypto/cccmac.h>
#include <corecrypto/cc_error.h>

// times x in GF(2^128), big-endian, without a branch on the value
static void double_block(uint8_t* out, const uint8_t* in) {
	const uint8_t carry = in[0] >> 7;
	for (size_t i = 0; i < CMAC_BLOCKSIZE; ++i)
		out[i] = (uint8_t)(in[i] << 1) | (i + 1 < CMAC_BLOCKSIZE ? in[i + 1] >> 7 : 0);
	out[CMAC_BLOCKSIZE - 1] ^= (uint8_t)(0 - carry) & 0x87;
}

int cccmac_init(const struct ccmode_cbc* cbc, cccmac_ctx_t ctx, int key_length, const void* key) {
	if (cbc->block_size != CMAC_BLOCKSIZE || key_length <= 0)
		return CCERR_PARAMETER;
	const int status = cccbc_init(cbc, cccmac_mode_sym_ctx(cbc, ctx), (size_t)key_length, key);
	if (status != CCERR_OK)
		return status;

	CCCMAC_HDR(ctx)->cbc = cbc;
	CCCMAC_HDR(ctx)->buffered = 0;

	// section 6.1: K1 and K2 come from the encryption of a block of zeros
	uint8_t l[CMAC_BLOCKSIZE] = {0};
	cccbc_iv_decl(cccmac_iv_size(cbc), iv);
	cccbc_set_iv(cbc, iv, NULL);
	cccbc_update(cbc, cccmac_mode_sym_ctx(cbc, ctx), iv, 1, l, l);
	double_block(cccmac_k1(ctx), l);
	double_block(cccmac_k2(ctx), cccmac_k1(ctx));
	cc_clear(sizeof l, l);

	cccbc_set_iv(cbc, cccmac_mode_iv(cbc, ctx), NULL);
	return CCERR_OK;
}

// Blocks that are not the last one of the message. The state of the MAC is the IV of the chain.
void cccmac_block_update(const struct ccmode_cbc* cbc, cccmac_ctx_t ctx, size_t nblocks, const void* data) {
	const uint8_t* input = data;
	uint8_t ignored[CMAC_BLOCKSIZE];
	for (size_t i = 0; i < nblocks; ++i)
		cccbc_update(cbc, cccmac_mode_sym_ctx(cbc, ctx), cccmac_mode_iv(cbc, ctx), 1, input + i * CMAC_BLOCKSIZE, ignored);
	cc_clear(sizeof ignored, ignored);
}

// The rest of the message, with its last block, which is full or not. out gets a whole block.
void cccmac_final(const struct ccmode_cbc* cbc, cccmac_ctx_t ctx, size_t nbytes, const void* in, void* out) {
	const uint8_t* input = in;
	if (nbytes > CMAC_BLOCKSIZE) {
		const size_t blocks = (nbytes - 1) / CMAC_BLOCKSIZE;
		cccmac_block_update(cbc, ctx, blocks, input);
		input += blocks * CMAC_BLOCKSIZE;
		nbytes -= blocks * CMAC_BLOCKSIZE;
	}

	uint8_t last[CMAC_BLOCKSIZE] = {0};
	if (nbytes > 0)
		cc_copy(nbytes, last, input);
	if (nbytes == CMAC_BLOCKSIZE) {
		cc_xor(CMAC_BLOCKSIZE, last, last, cccmac_k1(ctx));
	} else {
		last[nbytes] = 0x80;
		cc_xor(CMAC_BLOCKSIZE, last, last, cccmac_k2(ctx));
	}
	cccbc_update(cbc, cccmac_mode_sym_ctx(cbc, ctx), cccmac_mode_iv(cbc, ctx), 1, last, last);
	cc_copy(CMAC_BLOCKSIZE, out, last);
	cc_clear(sizeof last, last);
}

void cccmac_update(cccmac_ctx_t ctx, size_t dataLength, const void* data) {
	const struct ccmode_cbc* const cbc = cccmac_cbc(ctx);
	uint8_t* const buffer = CCCMAC_HDR(ctx)->buffer;
	const uint8_t* input = data;

	while (dataLength > 0) {
		// a full block stays in the buffer until more data shows that it is not the last one
		if (CCCMAC_HDR(ctx)->buffered == CMAC_BLOCKSIZE) {
			cccmac_block_update(cbc, ctx, 1, buffer);
			CCCMAC_HDR(ctx)->buffered = 0;
		}
		const size_t room = CMAC_BLOCKSIZE - CCCMAC_HDR(ctx)->buffered;
		const size_t part = dataLength < room ? dataLength : room;
		cc_copy(part, buffer + CCCMAC_HDR(ctx)->buffered, input);
		CCCMAC_HDR(ctx)->buffered += part;
		input += part;
		dataLength -= part;
	}
}

// dataLength is the length of the tag; a shorter one is the start of the block (section 6.2, step 7).
void cccmac_final_generate(cccmac_ctx_t ctx, size_t dataLength, void* macOut) {
	uint8_t mac[CMAC_BLOCKSIZE];
	cccmac_final(cccmac_cbc(ctx), ctx, CCCMAC_HDR(ctx)->buffered, CCCMAC_HDR(ctx)->buffer, mac);
	cc_copy(dataLength < sizeof mac ? dataLength : sizeof mac, macOut, mac);
	cc_clear(sizeof mac, mac);
	CCCMAC_HDR(ctx)->buffered = 0;
}

void cccmac_one_shot_generate(const struct ccmode_cbc* cbc, int key_size, const void* key, size_t dataLength, const uint8_t* data,
                              int block_size, void* macOut) {
	cccmac_mode_decl(cbc, ctx);
	if (cccmac_init(cbc, ctx, key_size, key) == CCERR_OK) {
		cccmac_update(ctx, dataLength, data);
		cccmac_final_generate(ctx, (size_t)block_size, macOut);
	} else {
		// there is no result to return an error in, so do not leave the output as it was
		cc_clear((size_t)block_size, macOut);
	}
	cccmac_mode_clear(cbc, ctx);
}

// The key is 128 bits: this interface has no length for it.
void cccmac(const struct ccmode_cbc* cbc, const void* key, size_t data_len, const void* data, void* mac) {
	cccmac_one_shot_generate(cbc, CCAES_KEY_SIZE_128, key, data_len, data, CMAC_BLOCKSIZE, mac);
}

const struct ccmode_cbc* cccmac_cbc(cccmac_ctx_t ctx) {
	return CCCMAC_HDR(ctx)->cbc;
}
