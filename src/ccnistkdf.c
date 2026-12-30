/* SPDX-License-Identifier: GPL-3.0-only */

// Key derivation of NIST SP 800-108 with HMAC. The counter i and the length L are 32 bits, big-endian, and the fixed data
// of the functions that take a label and a context is Label | 0x00 | Context | L, with L in bits.

#include <corecrypto/ccnistkdf.h>
#include <corecrypto/cchmac.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/cc_priv.h>
#include <stdbool.h>

struct fixed_data {
	size_t parts;
	size_t sizes[4];
	const void* data[4];
	uint8_t zero;
	uint8_t length[4];
};

static void fixed_data_from_label(struct fixed_data* fixed, size_t label_len, const void* label, size_t context_len, const void* context, size_t dk_len) {
	fixed->zero = 0;
	CC_STORE32_BE((uint32_t)(dk_len * 8), fixed->length);
	fixed->parts = 4;
	fixed->sizes[0] = label_len;
	fixed->data[0] = label;
	fixed->sizes[1] = 1;
	fixed->data[1] = &fixed->zero;
	fixed->sizes[2] = context_len;
	fixed->data[2] = context;
	fixed->sizes[3] = sizeof fixed->length;
	fixed->data[3] = fixed->length;
}

static void fixed_data_from_buffer(struct fixed_data* fixed, size_t size, const void* data) {
	fixed->parts = 1;
	fixed->sizes[0] = size;
	fixed->data[0] = data;
}

// Counter mode has no feedback: K(i) = HMAC(KI, i | fixed). Feedback mode: K(i) = HMAC(KI, K(i - 1) | i | fixed), with
// K(0) = IV and the counter left out if the caller says so.
static int derive(const struct ccdigest_info* di, bool feedback, bool use_counter, size_t kdk_len, const void* kdk,
                  const struct fixed_data* fixed, size_t iv_len, const void* iv, size_t dk_len, uint8_t* dk) {
	const size_t hash_len = di->output_size;
	// L is a field of 32 bits, so the length in bits has to fit
	if (dk_len == 0 || dk == NULL || kdk == NULL || dk_len > UINT32_MAX / 8)
		return CCERR_PARAMETER;

	uint8_t block[hash_len];
	cchmac_di_decl(di, hmac);
	uint32_t counter = 1;
	for (size_t done = 0; done < dk_len; ++counter) {
		uint8_t counter_bytes[4];
		CC_STORE32_BE(counter, counter_bytes);

		cchmac_init(di, hmac, kdk_len, kdk);
		if (feedback && counter == 1 && iv_len > 0)
			cchmac_update(di, hmac, iv_len, iv);
		else if (feedback && counter > 1)
			cchmac_update(di, hmac, hash_len, block);
		if (use_counter)
			cchmac_update(di, hmac, sizeof counter_bytes, counter_bytes);
		for (size_t i = 0; i < fixed->parts; ++i)
			if (fixed->sizes[i] > 0)
				cchmac_update(di, hmac, fixed->sizes[i], fixed->data[i]);
		cchmac_final(di, hmac, block);

		const size_t part = dk_len - done < hash_len ? dk_len - done : hash_len;
		cc_copy(part, dk + done, block);
		done += part;
	}
	cchmac_di_clear(di, hmac);
	cc_clear(sizeof block, block);
	return CCERR_OK;
}

int ccnistkdf_ctr_hmac(const struct ccdigest_info* di, size_t kdkLen, const void* kdk, size_t labelLen, const void* label,
                       size_t contextLen, const void* context, size_t dkLen, void* dk) {
	struct fixed_data fixed;
	fixed_data_from_label(&fixed, labelLen, label, contextLen, context, dkLen);
	return derive(di, false, true, kdkLen, kdk, &fixed, 0, NULL, dkLen, dk);
}

int ccnistkdf_ctr_hmac_fixed(const struct ccdigest_info* di, size_t kdkLen, const void* kdk, size_t fixedDataLen, const void* fixedData,
                             size_t dkLen, void* dk) {
	struct fixed_data fixed;
	fixed_data_from_buffer(&fixed, fixedDataLen, fixedData);
	return derive(di, false, true, kdkLen, kdk, &fixed, 0, NULL, dkLen, dk);
}

int ccnistkdf_fb_hmac(const struct ccdigest_info* di, int use_counter, size_t kdkLen, const void* kdk, size_t labelLen, const void* label,
                      size_t contextLen, const void* context, size_t ivLen, const void* iv, size_t dkLen, void* dk) {
	struct fixed_data fixed;
	fixed_data_from_label(&fixed, labelLen, label, contextLen, context, dkLen);
	return derive(di, true, use_counter != 0, kdkLen, kdk, &fixed, ivLen, iv, dkLen, dk);
}

int ccnistkdf_fb_hmac_fixed(const struct ccdigest_info* di, int use_counter, size_t kdkLen, const void* kdk, size_t fixedDataLen,
                            const void* fixedData, size_t ivLen, const void* iv, size_t dkLen, void* dk) {
	struct fixed_data fixed;
	fixed_data_from_buffer(&fixed, fixedDataLen, fixedData);
	return derive(di, true, use_counter != 0, kdkLen, kdk, &fixed, ivLen, iv, dkLen, dk);
}

// This is a stub. SP 800-108 makes the counter of this mode optional, and the function has no argument that says which.
int ccnistkdf_dpi_hmac(const struct ccdigest_info* di, size_t kdkLen, const void* kdk, size_t labelLen, const void* label,
                       size_t contextLen, const void* context, size_t dkLen, void* dk) {
	return CCERR_INTERNAL;
}
