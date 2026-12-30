/* SPDX-License-Identifier: GPL-3.0-only */

/*
 * ECIES with AES-GCM, as SecKey.h describes it for the kSecKeyAlgorithmECIESEncryption...AESGCM algorithms: ECDH with an
 * ephemeral key, the KDF of ANSI X9.63, and the message is the ephemeral public key, the ciphertext and the tag. The legacy
 * algorithms have an IV of 16 zero bytes, the "variable IV" ones take it from the KDF, after the key.
 */

#include <corecrypto/ccansikdf.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/ccecies.h>
#include <string.h>

#define ECIES_IV_SIZE 16
#define ECIES_MAX_KEY_SIZE 32

static size_t ephemeral_size(ccec_pub_ctx_t key, uint32_t options) {
	return (options & ECIES_EXPORT_PUB_COMPACT) ? ccec_compact_export_size(0, key) : ccec_export_pub_size(key);
}

void ccecies_encrypt_gcm_setup(ccecies_gcm_t ecies, const struct ccdigest_info* di, struct ccrng_state* rng, const struct ccmode_gcm* aes_gcm_enc,
                               uint32_t cipher_key_size, uint32_t mac_tag_size, uint32_t options) {
	ecies->di = di;
	ecies->rng = rng;
	ecies->gcm = aes_gcm_enc;
	ecies->key_length = cipher_key_size;
	ecies->mac_length = mac_tag_size;
	ecies->options = options;
}

void ccecies_decrypt_gcm_setup(ccecies_gcm_t ecies, const struct ccdigest_info* di, const struct ccmode_gcm* aes_gcm_dec, uint32_t cipher_key_size,
                               uint32_t mac_tag_size, uint32_t options) {
	ccecies_encrypt_gcm_setup(ecies, di, NULL, aes_gcm_dec, cipher_key_size, mac_tag_size, options);
}

size_t ccecies_encrypt_gcm_ciphertext_size(ccec_pub_ctx_t public_key, ccecies_gcm_t ecies, size_t plaintext_len) {
	return ephemeral_size(public_key, ecies->options) + plaintext_len + ecies->mac_length;
}

// 0 for a message that is too short to have a plaintext
size_t ccecies_decrypt_gcm_plaintext_size(ccec_full_ctx_t full_key, ccecies_gcm_t ecies, size_t ciphertext_len) {
	const size_t overhead = ephemeral_size(ccec_ctx_pub(full_key), ecies->options) + ecies->mac_length;
	return ciphertext_len < overhead ? 0 : ciphertext_len - overhead;
}

// The part both directions share: the key and the IV from the ECDH secret, and AES-GCM over the text. gcm_finalize writes
// the tag when it encrypts and compares it when it decrypts.
static int seal(const ccecies_gcm_t ecies, ccec_full_ctx_t own, ccec_pub_ctx_t peer, size_t ephemeral_len, const uint8_t* ephemeral,
                size_t info1_len, const void* info1, size_t info2_len, const void* info2, size_t len, const uint8_t* in, uint8_t* out, uint8_t* tag) {
	if (ecies->key_length > ECIES_MAX_KEY_SIZE)
		return CCERR_PARAMETER;

	uint8_t secret[ccec_ctx_size(peer)], derived[ECIES_MAX_KEY_SIZE + ECIES_IV_SIZE];
	size_t secret_len = sizeof secret;
	int status = ccecdh_compute_shared_secret(own, peer, &secret_len, secret, ecies->rng);

	const bool with_ephemeral = (ecies->options & (ECIES_EPH_PUBKEY_IN_SHAREDINFO1 | ECIES_EPH_PUBKEY_AND_SHAREDINFO1)) != 0;
	const bool zero_iv = (ecies->options & ECIES_LEGACY_IV) != 0;
	const size_t info_len = info1_len + (with_ephemeral ? ephemeral_len : 0);
	uint8_t info[info_len + 1];
	if (with_ephemeral)
		memcpy(info, ephemeral, ephemeral_len);
	if (info1_len > 0)
		memcpy(info + info_len - info1_len, info1, info1_len);

	memset(derived, 0, sizeof derived);
	if (status == CCERR_OK)
		status = ccansikdf_x963(ecies->di, secret_len, secret, info_len, info, ecies->key_length + (zero_iv ? 0 : ECIES_IV_SIZE), derived);

	ccgcm_ctx_decl(ecies->gcm->size, gcm);
	if (status == CCERR_OK)
		status = ccgcm_init(ecies->gcm, gcm, ecies->key_length, derived);
	if (status == CCERR_OK)
		status = ccgcm_set_iv(ecies->gcm, gcm, ECIES_IV_SIZE, derived + ecies->key_length);
	if (status == CCERR_OK && info2_len > 0)
		status = ccgcm_aad(ecies->gcm, gcm, info2_len, info2);
	if (status == CCERR_OK)
		status = ccgcm_update(ecies->gcm, gcm, len, in, out);
	if (status == CCERR_OK)
		status = ccgcm_finalize(ecies->gcm, gcm, ecies->mac_length, tag);

	ccgcm_ctx_clear(ecies->gcm->size, gcm);
	cc_clear(sizeof secret, secret);
	cc_clear(sizeof derived, derived);
	return status;
}

int ccecies_encrypt_gcm(ccec_pub_ctx_t public_key, const ccecies_gcm_t ecies, size_t plaintext_len, const uint8_t* plaintext,
                        size_t sharedinfo1_byte_len, const void* sharedinfo_1, size_t sharedinfo2_byte_len, const void* sharedinfo_2,
                        size_t* encrypted_blob_len, uint8_t* encrypted_blob) {
	const ccec_const_cp_t cp = ccec_ctx_cp(public_key);
	const size_t size = ccecies_encrypt_gcm_ciphertext_size(public_key, ecies, plaintext_len);
	if (*encrypted_blob_len < size)
		return CCERR_PARAMETER;

	ccec_full_ctx_decl_cp(cp, ephemeral);
	const size_t ephemeral_len = ephemeral_size(public_key, ecies->options);
	int status;
	if (ecies->options & ECIES_EXPORT_PUB_COMPACT) {
		status = ccec_compact_generate_key(cp, ecies->rng, ephemeral);
		if (status == CCERR_OK)
			ccec_compact_export_pub(encrypted_blob, ccec_ctx_pub(ephemeral));
	} else {
		status = ccec_generate_key(cp, ecies->rng, ephemeral);
		if (status == CCERR_OK)
			ccec_export_pub(ccec_ctx_pub(ephemeral), encrypted_blob);
	}
	if (status == CCERR_OK)
		status = seal(ecies, ephemeral, public_key, ephemeral_len, encrypted_blob, sharedinfo1_byte_len, sharedinfo_1, sharedinfo2_byte_len, sharedinfo_2,
		              plaintext_len, plaintext, encrypted_blob + ephemeral_len, encrypted_blob + ephemeral_len + plaintext_len);
	ccec_full_ctx_clear_cp(cp, ephemeral);

	if (status == CCERR_OK)
		*encrypted_blob_len = size;
	else
		cc_clear(size, encrypted_blob);
	return status;
}

int ccecies_decrypt_gcm(ccec_full_ctx_t full_key, const ccecies_gcm_t ecies, size_t encrypted_blob_len, const uint8_t* encrypted_blob,
                        size_t sharedinfo1_byte_len, const void* sharedinfo_1, size_t sharedinfo2_byte_len, const void* sharedinfo_2,
                        size_t* plaintext_len, uint8_t* plaintext) {
	const ccec_const_cp_t cp = ccec_ctx_cp(full_key);
	const size_t ephemeral_len = ephemeral_size(ccec_ctx_pub(full_key), ecies->options);
	if (encrypted_blob_len < ephemeral_len + ecies->mac_length || ecies->mac_length > 16)
		return CCERR_PARAMETER;
	const size_t len = encrypted_blob_len - ephemeral_len - ecies->mac_length;
	if (*plaintext_len < len)
		return CCERR_PARAMETER;

	ccec_pub_ctx_decl_cp(cp, ephemeral);
	int status = (ecies->options & ECIES_EXPORT_PUB_COMPACT) ? ccec_compact_import_pub(cp, ephemeral_len, encrypted_blob, ephemeral)
	                                                         : ccec_import_pub(cp, ephemeral_len, encrypted_blob, ephemeral);
	if (status != 0)
		return CCERR_PARAMETER;

	uint8_t tag[16];
	memcpy(tag, encrypted_blob + ephemeral_len + len, ecies->mac_length);
	status = seal(ecies, full_key, ephemeral, ephemeral_len, encrypted_blob, sharedinfo1_byte_len, sharedinfo_1, sharedinfo2_byte_len, sharedinfo_2,
	              len, encrypted_blob + ephemeral_len, plaintext, tag);
	// a text whose tag is wrong is not handed out
	if (status == CCERR_OK)
		*plaintext_len = len;
	else
		cc_clear(len, plaintext);
	return status;
}
