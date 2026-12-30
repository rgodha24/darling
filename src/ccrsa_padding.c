/*
 * RSA message encodings of RFC 8017: EME-PKCS1-v1_5 (section 7.2), EME-OAEP (7.1) and EMSA-PSS (9.1), and encryption
 * with them. An encoded message is a number (cc_unit) in the encryption functions and octets in the signature ones.
 */
#include <corecrypto/ccrsa_priv.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/private/ccrsa_pss.h>
#include <string.h>

// 1 if x is 0, else 0, without a branch
static unsigned int is_zero(unsigned int x)
{
	return (~x & (x - 1)) >> 31;
}

int ccrsa_eme_pkcs1v15_encode(struct ccrng_state *rng,
		size_t r_size, cc_unit *r, size_t s_size,
		const uint8_t *s)
{
	if (r_size < 11 || s_size > r_size - 11)
		return CCERR_PARAMETER;

	uint8_t em[r_size];
	const size_t ps_len = r_size - s_size - 3;

	em[0] = 0;
	em[1] = 2;
	if (ccrng_generate(rng, ps_len, em + 2))
		return CCERR_INTERNAL;
	for (size_t i = 0; i < ps_len; i++)
	{
		while (em[2 + i] == 0)
		{
			if (ccrng_generate(rng, 1, em + 2 + i))
				return CCERR_INTERNAL;
		}
	}
	em[2 + ps_len] = 0;
	memcpy(em + 3 + ps_len, s, s_size);

	const int status = ccn_read_uint(ccn_nof_size(r_size), r, r_size, em);
	cc_clear(r_size, em);
	return status ? CCERR_INTERNAL : CCERR_OK;
}

int ccrsa_eme_pkcs1v15_decode(size_t *r_size, uint8_t *r,
		size_t s_size, cc_unit *s)
{
	if (s_size < 11)
		return CCERR_PARAMETER;

	uint8_t em[s_size];
	ccn_write_uint(ccn_nof_size(s_size), s, s_size, em);

	// the whole message is looked at, wherever it goes wrong
	unsigned int good = is_zero(em[0]) & is_zero(em[1] ^ 2), found = 0;
	size_t message = 0;
	for (size_t i = 2; i < s_size; i++)
	{
		const unsigned int first = is_zero(em[i]) & (found ^ 1);
		message |= (size_t)0 - first & (i + 1);
		found |= first;
	}
	good &= found & (message >= 11);

	int status = CCERR_PARAMETER;
	if (good && s_size - message <= *r_size)
	{
		*r_size = s_size - message;
		memcpy(r, em + message, *r_size);
		status = CCERR_OK;
	}
	cc_clear(s_size, em);
	return status;
}

int ccrsa_oaep_encode_parameter(const struct ccdigest_info* di,
                                struct ccrng_state *rng,
                                size_t r_size, cc_unit *r,
                                size_t message_len, const uint8_t *message,
                                size_t parameter_data_len, const uint8_t *parameter_data)
{
	const size_t h_len = di->output_size;

	if (r_size < 2 * h_len + 2 || message_len > r_size - 2 * h_len - 2)
		return CCERR_PARAMETER;

	uint8_t em[r_size];
	uint8_t *seed = em + 1, *db = seed + h_len;
	const size_t db_len = r_size - h_len - 1;

	em[0] = 0;
	if (ccrng_generate(rng, h_len, seed))
		return CCERR_INTERNAL;
	ccdigest(di, parameter_data_len, parameter_data, db);
	memset(db + h_len, 0, db_len - h_len - message_len - 1);
	db[db_len - message_len - 1] = 1;
	memcpy(db + db_len - message_len, message, message_len);
	ccrsa_mgf1_xor(di, seed, h_len, db, db_len);
	ccrsa_mgf1_xor(di, db, db_len, seed, h_len);

	const int status = ccn_read_uint(ccn_nof_size(r_size), r, r_size, em);
	cc_clear(r_size, em);
	return status ? CCERR_INTERNAL : CCERR_OK;
}

int ccrsa_oaep_decode_parameter(const struct ccdigest_info* di,
                                size_t *r_len, uint8_t *r,
                                size_t s_size, cc_unit *s,
                                size_t parameter_data_len, const uint8_t *parameter_data)
{
	const size_t h_len = di->output_size;

	if (s_size < 2 * h_len + 2)
		return CCERR_PARAMETER;

	uint8_t em[s_size], l_hash[h_len];
	uint8_t *seed = em + 1, *db = seed + h_len;
	const size_t db_len = s_size - h_len - 1;

	ccn_write_uint(ccn_nof_size(s_size), s, s_size, em);
	ccdigest(di, parameter_data_len, parameter_data, l_hash);
	ccrsa_mgf1_xor(di, db, db_len, seed, h_len);
	ccrsa_mgf1_xor(di, seed, h_len, db, db_len);

	// which of the checks failed must not show (section 7.1.2, step 3g)
	unsigned int wrong = em[0], found = 0;
	size_t message = 0;
	for (size_t i = 0; i < h_len; i++)
		wrong |= db[i] ^ l_hash[i];
	for (size_t i = h_len; i < db_len; i++)
	{
		const unsigned int first = is_zero(db[i] ^ 1) & (found ^ 1);
		message |= (size_t)0 - first & (i + 1);
		found |= first;
		wrong |= (found ^ 1) & (is_zero(db[i]) ^ 1);
	}
	wrong |= found ^ 1;

	int status = CCERR_PARAMETER;
	if (!wrong && db_len - message <= *r_len)
	{
		*r_len = db_len - message;
		memcpy(r, db + message, *r_len);
		status = CCERR_OK;
	}
	cc_clear(s_size, em);
	return status;
}

static int encrypt_encoded(ccrsa_pub_ctx_t key, size_t size, cc_unit *m, size_t *r_size, uint8_t *r)
{
	const cc_size n = ccrsa_ctx_n(key);
	const int status = ccrsa_pub_crypt(key, m, m);

	if (status == CCERR_OK)
	{
		ccn_write_uint(n, m, size, r);
		*r_size = size;
	}
	return status;
}

int ccrsa_encrypt_eme_pkcs1v15(ccrsa_pub_ctx_t key,
                           struct ccrng_state *rng,
                           size_t *r_size, uint8_t *r,
                           size_t s_size, const uint8_t *s)
{
	const size_t size = ccrsa_block_size(key);
	cc_unit m[ccrsa_ctx_n(key)];

	if (*r_size < size)
		return CCERR_PARAMETER;
	memset(m, 0, sizeof m);
	const int status = ccrsa_eme_pkcs1v15_encode(rng, size, m, s_size, s);
	return status ? status : encrypt_encoded(key, size, m, r_size, r);
}

int ccrsa_encrypt_oaep(ccrsa_pub_ctx_t key,
                   const struct ccdigest_info* di,
                   struct ccrng_state *rng,
                   size_t *r_size, uint8_t *r,
                   size_t s_size, uint8_t *s,
                   size_t parameter_data_len,
                   const uint8_t *parameter_data)
{
	const size_t size = ccrsa_block_size(key);
	cc_unit m[ccrsa_ctx_n(key)];

	if (*r_size < size)
		return CCERR_PARAMETER;
	memset(m, 0, sizeof m);
	const int status = ccrsa_oaep_encode_parameter(di, rng, size, m, s_size, s, parameter_data_len, parameter_data);
	return status ? status : encrypt_encoded(key, size, m, r_size, r);
}

// m (ccrsa_ctx_n(key) units) = the encoded message in the ciphertext s
static int decrypt_encoded(ccrsa_full_ctx_t key, cc_unit *m, size_t s_size, const uint8_t *s)
{
	if (s_size != ccrsa_block_size(ccrsa_ctx_public(key)) || ccn_read_uint(ccrsa_ctx_n(key), m, s_size, s))
		return CCERR_PARAMETER;
	return ccrsa_priv_crypt(key, m, m);
}

int ccrsa_decrypt_eme_pkcs1v15(ccrsa_full_ctx_t key,
                           size_t *r_size, uint8_t *r,
                           size_t s_size, uint8_t *s)
{
	cc_unit m[ccrsa_ctx_n(key)];
	int status = decrypt_encoded(key, m, s_size, s);

	if (status == CCERR_OK)
		status = ccrsa_eme_pkcs1v15_decode(r_size, r, s_size, m);
	cc_clear(sizeof m, m);
	return status;
}

int ccrsa_decrypt_oaep(ccrsa_full_ctx_t key,
                   const struct ccdigest_info* di,
                   size_t *r_size, uint8_t *r,
                       size_t c_size, uint8_t *c,
                       size_t parameter_data_len,
                       const uint8_t *parameter_data)
{
	cc_unit m[ccrsa_ctx_n(key)];
	int status = decrypt_encoded(key, m, c_size, c);

	if (status == CCERR_OK)
		status = ccrsa_oaep_decode_parameter(di, r_size, r, c_size, m, parameter_data_len, parameter_data);
	cc_clear(sizeof m, m);
	return status;
}

// di1 is the hash of the message, di2 the one of the mask generation function
int ccrsa_emsa_pss_encode(const struct ccdigest_info* di1, const struct ccdigest_info* di2, size_t salt_len, const void* salt, size_t data_len, const void* data, size_t output_bits, void* output)
{
	static const uint8_t zeros[8];
	const size_t h_len = di1->output_size, em_len = (output_bits + 7) / 8;
	uint8_t *em = output;

	if (data_len != h_len || em_len < h_len + 2 || salt_len > em_len - h_len - 2)
		return CCERR_PARAMETER;

	const size_t db_len = em_len - h_len - 1;
	uint8_t *h = em + db_len;

	ccdigest_di_decl(di1, ctx);
	ccdigest_init(di1, ctx);
	ccdigest_update(di1, ctx, sizeof zeros, zeros);
	ccdigest_update(di1, ctx, h_len, data);
	ccdigest_update(di1, ctx, salt_len, salt);
	ccdigest_final(di1, ctx, h);

	memset(em, 0, db_len - salt_len - 1);
	em[db_len - salt_len - 1] = 1;
	memcpy(em + db_len - salt_len, salt, salt_len);
	ccrsa_mgf1_xor(di2, h, h_len, em, db_len);
	em[0] &= 0xff >> (8 * em_len - output_bits);
	em[em_len - 1] = 0xbc;
	return CCERR_OK;
}

int ccrsa_emsa_pss_decode(const struct ccdigest_info* di1, const struct ccdigest_info* di2, size_t salt_len, size_t data_len, const void* data, size_t output_bits, void* output)
{
	if (data_len != di1->output_size)
		return CCERR_PARAMETER;
	return ccrsa_pss_encoding_matches(di1, di2, data, salt_len, output, (output_bits + 7) / 8, output_bits)
		? CCERR_OK : CCERR_INVALID_SIGNATURE;
}
