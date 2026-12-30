#include <corecrypto/ccpad.h>
#include <corecrypto/cc.h>
#include <stdbool.h>
#include <string.h>

/*
 * Ciphertext stealing for CBC (addendum to NIST SP 800-38A). With d bytes in the last block, 1 <= d <= block size, the
 * ciphertext is as long as the plaintext, and the variants differ in the order of its last two blocks:
 *   CS1: C*(n-1) (d bytes), C(n)
 *   CS2: as CS1 when d is the block size, as CS3 otherwise
 *   CS3: C(n), C*(n-1), always; RFC 3962 uses it
 * All of them need more than one block, except that a single full block is plain CBC. The result is the number of bytes
 * written, 0 for a length that is not possible.
 */

typedef enum {
	CTS_CS1,
	CTS_CS2,
	CTS_CS3,
} cts_variant_t;

static bool cts_swaps(cts_variant_t variant, size_t last, size_t block_size)
{
	return variant == CTS_CS3 || (variant == CTS_CS2 && last != block_size);
}

static size_t cts_encrypt(cts_variant_t variant, const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,
                          size_t nbytes, const void *in, void *out)
{
	const size_t block_size = cccbc_block_size(cbc);
	if (block_size == 0 || nbytes < block_size)
		return 0;
	if (nbytes == block_size)
		return cccbc_update(cbc, ctx, iv, 1, in, out) == 0 ? nbytes : 0;

	const size_t last = (nbytes - 1) % block_size + 1;
	const size_t head = nbytes - last - block_size;
	const uint8_t *input = in;
	uint8_t *output = out;

	/* the last plaintext block, with zeros up to the block size */
	uint8_t tail[block_size];
	memcpy(tail, input + head + block_size, last);
	memset(tail + last, 0, block_size - last);

	uint8_t before[block_size], end[block_size];
	int status = 0;
	if (head)
		status = cccbc_update(cbc, ctx, iv, head / block_size, input, output);
	if (status == 0)
		status = cccbc_update(cbc, ctx, iv, 1, input + head, before);
	if (status == 0)
		status = cccbc_update(cbc, ctx, iv, 1, tail, end);

	if (status == 0) {
		if (cts_swaps(variant, last, block_size)) {
			memcpy(output + head, end, block_size);
			memcpy(output + head + block_size, before, last);
		} else {
			memcpy(output + head, before, last);
			memcpy(output + head + last, end, block_size);
		}
	}
	cc_clear(block_size, tail);
	return status == 0 ? nbytes : 0;
}

static size_t cts_decrypt(cts_variant_t variant, const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,
                          size_t nbytes, const void *in, void *out)
{
	const size_t block_size = cccbc_block_size(cbc);
	if (block_size == 0 || nbytes < block_size)
		return 0;
	if (nbytes == block_size)
		return cccbc_update(cbc, ctx, iv, 1, in, out) == 0 ? nbytes : 0;

	const size_t last = (nbytes - 1) % block_size + 1;
	const size_t head = nbytes - last - block_size;
	const uint8_t *input = in;
	uint8_t *output = out;

	uint8_t before[block_size], end[block_size];
	if (cts_swaps(variant, last, block_size)) {
		memcpy(end, input + head, block_size);
		memcpy(before, input + head + block_size, last);
	} else {
		memcpy(before, input + head, last);
		memcpy(end, input + head + last, block_size);
	}

	/*
	 * With zeros for the IV the last ciphertext block decrypts to C(n-1) xor the padded plaintext. The padding is zeros,
	 * so the bytes of C(n-1) that were not sent are there to read.
	 */
	uint8_t mixed[block_size];
	cccbc_iv_decl(block_size, no_iv);
	cccbc_set_iv(cbc, no_iv, NULL);
	int status = cccbc_update(cbc, ctx, no_iv, 1, end, mixed);
	memcpy(before + last, mixed + last, block_size - last);

	if (status == 0 && head)
		status = cccbc_update(cbc, ctx, iv, head / block_size, input, output);
	if (status == 0)
		status = cccbc_update(cbc, ctx, iv, 1, before, output + head);
	if (status == 0) {
		cc_xor(last, output + head + block_size, mixed, before);
		/* the chain goes on from the last block that was encrypted */
		cccbc_set_iv(cbc, iv, end);
	}
	cc_clear(block_size, mixed);
	return status == 0 ? nbytes : 0;
}

#define CTS_FUNCTIONS(number)                                                                                  \
size_t ccpad_cts##number##_encrypt(const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,                 \
                                   size_t nbytes, const void *in, void *out)                                   \
{                                                                                                              \
	return cts_encrypt(CTS_CS##number, cbc, ctx, iv, nbytes, in, out);                                     \
}                                                                                                              \
                                                                                                               \
size_t ccpad_cts##number##_decrypt(const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,                 \
                                   size_t nbytes, const void *in, void *out)                                   \
{                                                                                                              \
	return cts_decrypt(CTS_CS##number, cbc, ctx, iv, nbytes, in, out);                                     \
}

CTS_FUNCTIONS(1)
CTS_FUNCTIONS(2)
CTS_FUNCTIONS(3)

/*
 * PKCS #7 padding (RFC 5652 section 6.3): the last block is filled with k
 * bytes of value k, 1 <= k <= block size, so a full block of padding follows
 * input whose length is a multiple of the block size.
 *
 * Decryption never reports bad padding (ccpad.h); ccpad_pkcs7_decode returns
 * the number of padding bytes to drop from the end of the last block.
 */

/* 1 if a < b, for a, b < 2^31 */
static inline uint32_t pad_less(uint32_t a, uint32_t b)
{
	return (a - b) >> 31;
}

/*
 * QUIRK: only the last byte k of the block is looked at: 1 <= k <= block size
 * drops k bytes whatever the other k - 1 bytes hold, any other k drops nothing.
 * ccpad.h describes dropping the whole block when the padding does not check
 * out; macOS does not do that.
 * Evidence: black-box observation (tier 2) of ccpad_pkcs7_decode and of
 * CCCrypt(kCCDecrypt, kCCOptionPKCS7Padding) on macOS 10.14.4 (x86_64) and
 * macOS 26.7.3 (x86_64), which agree: last byte 0, 17 or 255 -> 0;
 * "... 01 02" -> 2; "... 04 03 03" -> 3; "0f" followed by fifteen "10" -> 16.
 * Test: darling tests/src/commoncrypto_dh_modexp_pkcs7.c, test_quirk_pkcs7_padding_bytes_unchecked,
 * and tests/standalone/dh_modexp_pkcs7.c in this repository.
 * The value is computed without branches on the block contents.
 */
size_t ccpad_pkcs7_decode(const size_t block_size, const uint8_t* last_block)
{
	if (block_size == 0 || block_size > 255)
		return 0;

	const uint32_t size = (uint32_t)block_size;
	const uint32_t pad = last_block[size - 1];
	const uint32_t usable = (1 ^ pad_less(pad, 1)) & (1 ^ pad_less(size, pad));
	return (size_t)(pad & ((uint32_t)0 - usable));
}

/* bytes of input that go into full blocks, and the padded last block */
static size_t pad_last_block(size_t block_size, size_t nbytes, const void *in, uint8_t *block)
{
	const size_t full = nbytes - nbytes % block_size;
	const size_t rest = nbytes - full;

	memcpy(block, (const uint8_t *)in + full, rest);
	memset(block + rest, (int)(block_size - rest), block_size - rest);
	return full;
}

size_t ccpad_pkcs7_encrypt(const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,
                         size_t nbytes, const void *in, void *out)
{
	const size_t block_size = cccbc_block_size(cbc);
	if (block_size == 0 || block_size > 255)
		return 0;

	uint8_t block[block_size];
	const size_t full = pad_last_block(block_size, nbytes, in, block);

	if (full)
		cccbc_update(cbc, ctx, iv, full / block_size, in, out);
	cccbc_update(cbc, ctx, iv, 1, block, (uint8_t *)out + full);

	cc_clear(block_size, block);
	return full + block_size;
}

size_t ccpad_pkcs7_decrypt(const struct ccmode_cbc *cbc, cccbc_ctx *ctx, cccbc_iv *iv,
                           size_t nbytes, const void *in, void *out)
{
	const size_t block_size = cccbc_block_size(cbc);
	if (block_size == 0 || nbytes == 0 || nbytes % block_size)
		return 0;

	cccbc_update(cbc, ctx, iv, nbytes / block_size, in, out);
	const uint8_t *last = (const uint8_t *)out + nbytes - block_size;
	return nbytes - ccpad_pkcs7_decode(block_size, last);
}

size_t ccpad_pkcs7_ecb_encrypt(const struct ccmode_ecb *ecb, ccecb_ctx *ctx,
                             size_t nbytes, const void *in, void *out)
{
	const size_t block_size = ccecb_block_size(ecb);
	if (block_size == 0 || block_size > 255)
		return 0;

	uint8_t block[block_size];
	const size_t full = pad_last_block(block_size, nbytes, in, block);

	if (full)
		ccecb_update(ecb, ctx, full / block_size, in, out);
	ccecb_update(ecb, ctx, 1, block, (uint8_t *)out + full);

	cc_clear(block_size, block);
	return full + block_size;
}

size_t ccpad_pkcs7_ecb_decrypt(const struct ccmode_ecb *ecb, ccecb_ctx *ecb_key,
                               size_t nbytes, const void *in, void *out)
{
	const size_t block_size = ccecb_block_size(ecb);
	if (block_size == 0 || nbytes == 0 || nbytes % block_size)
		return 0;

	ccecb_update(ecb, ecb_key, nbytes / block_size, in, out);
	const uint8_t *last = (const uint8_t *)out + nbytes - block_size;
	return nbytes - ccpad_pkcs7_decode(block_size, last);
}

/*
 * XTS over any length of at least one block, with ciphertext stealing (IEEE Std 1619-2007 sections 5.3.2 and 5.4.2).
 * Shorter data cannot be encrypted: nothing is written then.
 */

#define XTS_BLOCK_SIZE 16

void ccpad_xts_encrypt(const struct ccmode_xts *xts, ccxts_ctx *ctx, ccxts_tweak *tweak,
                       size_t nbytes, const void *in, void *out)
{
	const size_t full = nbytes / XTS_BLOCK_SIZE;
	const size_t rest = nbytes % XTS_BLOCK_SIZE;
	const uint8_t *input = in;
	uint8_t *output = out;

	if (full == 0 || ccxts_update(xts, ctx, tweak, full, input, output) == NULL || rest == 0)
		return;

	/* the last full ciphertext block gives its head away and its tail to the end of the last plaintext block */
	uint8_t *const stolen = output + (full - 1) * XTS_BLOCK_SIZE;
	uint8_t block[XTS_BLOCK_SIZE];
	memcpy(block, input + full * XTS_BLOCK_SIZE, rest);
	memcpy(block + rest, stolen + rest, XTS_BLOCK_SIZE - rest);
	memcpy(output + full * XTS_BLOCK_SIZE, stolen, rest);
	ccxts_update(xts, ctx, tweak, 1, block, stolen);
	cc_clear(sizeof block, block);
}

size_t ccpad_xts_decrypt(const struct ccmode_xts *xts, ccxts_ctx *ctx, ccxts_tweak *tweak,
                         size_t nbytes, const void *in, void *out)
{
	const size_t full = nbytes / XTS_BLOCK_SIZE;
	const size_t rest = nbytes % XTS_BLOCK_SIZE;
	const uint8_t *input = in;
	uint8_t *output = out;

	if (full == 0)
		return 0;
	if (rest == 0)
		return ccxts_update(xts, ctx, tweak, full, input, output) == NULL ? 0 : nbytes;

	uint8_t *now = NULL;
	if (full > 1)
		ccxts_update(xts, ctx, tweak, full - 1, input, output);
	now = ccxts_update(xts, ctx, tweak, 0, NULL, NULL);
	if (now == NULL)
		return 0;

	/* the last full block was encrypted with the tweak after the one its place has */
	uint8_t present[XTS_BLOCK_SIZE], block[XTS_BLOCK_SIZE], skipped[XTS_BLOCK_SIZE];
	memcpy(present, now, XTS_BLOCK_SIZE);
	memset(skipped, 0, sizeof skipped);
	if (ccxts_update(xts, ctx, tweak, 1, skipped, skipped) == NULL ||
	    ccxts_update(xts, ctx, tweak, 1, input + (full - 1) * XTS_BLOCK_SIZE, block) == NULL)
		return 0;

	uint8_t before[XTS_BLOCK_SIZE];
	memcpy(before, input + full * XTS_BLOCK_SIZE, rest);
	memcpy(before + rest, block + rest, XTS_BLOCK_SIZE - rest);
	memcpy(output + full * XTS_BLOCK_SIZE, block, rest);

	memcpy(now, present, XTS_BLOCK_SIZE);
	const bool ok = ccxts_update(xts, ctx, tweak, 1, before, output + (full - 1) * XTS_BLOCK_SIZE) != NULL;
	cc_clear(sizeof block, block);
	cc_clear(sizeof before, before);
	return ok ? nbytes : 0;
}
