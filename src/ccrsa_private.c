/*
 * RSA private keys: PKCS #1 encoding, the private operation, signatures and key generation.
 *
 * RFC 8017 (PKCS #1 v2.2): section 3.2 the two forms of a private key, 5.1.2 the operation with the Chinese remainder
 * theorem, 8 the signatures, A.1 the DER types. FIPS 186-4: B.3.1 the conditions on d, p and q, B.3.3 random probable
 * primes, C.3.1 the Miller-Rabin test and table C.3 its rounds.
 *
 * The layout of the key is the one of the published ccrsa.h (xnu, EXTERNAL_HEADERS/corecrypto): zp and zq have the same
 * number of units, and dp, dq and qinv as many.
 */
#include <corecrypto/ccrsa.h>
#include <corecrypto/ccrsa_priv.h>
#include <corecrypto/ccder.h>
#include <corecrypto/cc_error.h>
#include <corecrypto/private/dbn.h>
#include <corecrypto/private/ccn_extra.h>
#include <string.h>

#define MAX_MODULUS_UNITS ccn_nof(16384)
#define MIN_GENERATED_BITS 512

cczp_t ccrsa_ctx_private_zp(ccrsa_full_ctx_t fk)
{
	return (cczp_t)(struct cczp *)CCRSA_PRIV_CTX_T_PRIV(ccrsa_ctx_private(fk));
}

static cc_unit *zp_prime(cczp_t zp)
{
	return CCZP_T_PRIME(zp)->ccn;
}

// How many units each of p, q, dp, dq and qinv have room for (ccrsa_priv_ctx_size()).
static cc_size half_capacity(cc_size n)
{
	return ccn_nof(ccn_bitsof_n(n) / 2 + 1);
}

static void copy_padded(cc_size n, cc_unit *r, cc_size sn, const cc_unit *s)
{
	ccn_set(sn, r, s);
	ccn_zero(n - sn, r + sn);
}

// r (n units) = x^-1 mod m, for x < m. Fails if there is none.
static int inverse(cc_size n, cc_unit *r, const cc_unit *x, const cc_unit *m)
{
	// ccn_modular_multiplicative_inverse() keeps a signed number in the units of m
	cc_unit xx[n + 1], mm[n + 1], rr[n + 1];

	copy_padded(n + 1, xx, n, x);
	copy_padded(n + 1, mm, n, m);
	const int status = ccn_modular_multiplicative_inverse(n + 1, rr, xx, mm);
	if (status == 0)
		ccn_set(n, r, rr);
	cc_clear(sizeof xx, xx);
	cc_clear(sizeof rr, rr);
	return status ? CCERR_PARAMETER : CCERR_OK;
}

/*
 * d = e^-1 mod lcm(p - 1, q - 1), dp = d mod (p - 1), dq = d mod (q - 1) and qinv = q^-1 mod p. zm, zp and zq are
 * initialized; zp and zq have the same number of units.
 */
int ccrsa_crt_makekey(cczp_t zm, const cc_unit *e, cc_unit *d, cczp_t zp, cc_unit *dp, cc_unit *qinv, cczp_t zq, cc_unit *dq)
{
	const cc_size n = CCZP_T_ZP(zm)->n, h = CCZP_T_ZP(zp)->n, en = ccn_n(n, e);
	const cc_unit *p = zp_prime(zp), *q = zp_prime(zq);
	int status = CCERR_PARAMETER;

	if (en == 0 || !(e[0] & 1) || CCZP_T_ZP(zq)->n != h)
		return CCERR_PARAMETER;

	cc_unit p1[h], q1[h], l[2 * h], x[en], k[en], rest[en], quotient[2 * h + en], number[2 * h + en], factor[2 * h];
	const cc_size wide = 2 * h + en;

	ccn_sub1(h, p1, p, 1);
	ccn_sub1(h, q1, q, 1);
	ccn_lcm(h, l, p1, q1);

	// d = (1 + k * l) / e with k = -l^-1 mod e: the only inverse needed is one of a number below e
	dbn_divrem(2 * h, NULL, en, x, l, e);
	if (inverse(en, k, x, e))
		goto out;
	ccn_sub(en, k, e, k);
	ccn_zero(wide, number);
	for (cc_size i = 0; i < en; i++)
	{
		copy_padded(2 * h, factor, 2 * h, l);
		const cc_unit carry = ccn_addmul1(2 * h, number + i, factor, k[i]);
		number[2 * h + i] = carry;
	}
	ccn_add1(wide, number, number, 1);
	dbn_divrem(wide, quotient, en, rest, number, e);
	if (!dbn_is_zero(en, rest) || ccn_n(wide, quotient) > n)
		goto out;
	ccn_zero(n, d);
	ccn_set(wide < n ? wide : n, d, quotient);

	dbn_divrem(n, NULL, h, dp, d, p1);
	dbn_divrem(n, NULL, h, dq, d, q1);

	// p is a prime: q^-1 = q^(p - 2)
	ccn_sub1(h, p1, p1, 1);
	if (dbn_modexp(h, qinv, q, h, p1, p) == 0)
		status = CCERR_OK;
out:
	cc_clear(sizeof p1, p1);
	cc_clear(sizeof q1, q1);
	cc_clear(sizeof l, l);
	cc_clear(sizeof x, x);
	cc_clear(sizeof k, k);
	cc_clear(sizeof quotient, quotient);
	cc_clear(sizeof number, number);
	cc_clear(sizeof factor, factor);
	return status;
}

// Puts e, p, q and their product in the key. ccrsa_ctx_n(key) is the number of units the key has room for.
static int set_primes(ccrsa_full_ctx_t key, cc_size en, const cc_unit *e, cc_size pn, const cc_unit *p, cc_size qn, const cc_unit *q)
{
	const cc_size capacity = ccrsa_ctx_n(key);

	en = ccn_n(en, e);
	pn = ccn_n(pn, p);
	qn = ccn_n(qn, q);
	if (pn == 0 || qn == 0 || en == 0 || !(p[0] & q[0] & e[0] & 1))
		return CCERR_PARAMETER;

	const cc_size h = pn > qn ? pn : qn;
	cc_unit pp[h], qq[h], m[2 * h];
	copy_padded(h, pp, pn, p);
	copy_padded(h, qq, qn, q);
	ccn_mul(h, m, pp, qq);

	int status = CCERR_PARAMETER;
	const cc_size n = ccn_n(2 * h, m);
	if (n <= capacity && n <= MAX_MODULUS_UNITS && en <= n && h <= half_capacity(n))
	{
		cc_unit ee[n];
		copy_padded(n, ee, en, e);
		ccrsa_ctx_n(key) = n;
		status = ccrsa_init_pub(ccrsa_ctx_public(key), m, ee);
		if (status == CCERR_OK)
		{
			cczp_t zp = ccrsa_ctx_private_zp(key);
			CCZP_T_ZP(zp)->n = h;
			ccn_set(h, zp_prime(zp), pp);
			cczp_t zq = ccrsa_ctx_private_zq(key);
			CCZP_T_ZP(zq)->n = h;
			ccn_set(h, zp_prime(zq), qq);
			status = cczp_init(zp);
			if (status == CCERR_OK)
				status = cczp_init(zq);
		}
	}
	cc_clear(sizeof pp, pp);
	cc_clear(sizeof qq, qq);
	return status;
}

static int make_key(ccrsa_full_ctx_t key, cc_size en, const cc_unit *e, cc_size pn, const cc_unit *p, cc_size qn, const cc_unit *q)
{
	// p is the larger prime: CCRSAGetCRTComponents() takes no other order
	const int order = ccn_cmpn(pn, p, qn, q);
	if (order == 0)
		return CCERR_PARAMETER;
	const int status = order > 0 ? set_primes(key, en, e, pn, p, qn, q) : set_primes(key, en, e, qn, q, pn, p);
	if (status)
		return status;
	if (ccrsa_crt_makekey(ccrsa_ctx_zm(key), ccrsa_ctx_e(key), ccrsa_ctx_d(key), ccrsa_ctx_private_zp(key),
		ccrsa_ctx_private_dp(key), ccrsa_ctx_private_qinv(key), ccrsa_ctx_private_zq(key), ccrsa_ctx_private_dq(key)))
		return CCERR_PARAMETER;

	// ccrsa_priv_crypt() checks its result with the public key: this fails when p or q is not a prime
	cc_unit x[ccrsa_ctx_n(key)];
	ccn_zero(ccrsa_ctx_n(key), x);
	x[0] = 2;
	return ccrsa_priv_crypt(key, x, x);
}

int ccrsa_make_priv(ccrsa_full_ctx_t key, size_t expLen, const void* exp, size_t pLen, const void* p, size_t qLen, const void* q)
{
	const cc_size en = ccn_nof_size(expLen), pn = ccn_nof_size(pLen), qn = ccn_nof_size(qLen);

	if (en == 0 || pn == 0 || qn == 0 || en > MAX_MODULUS_UNITS || pn > MAX_MODULUS_UNITS || qn > MAX_MODULUS_UNITS)
		return CCERR_PARAMETER;

	cc_unit ee[en], pp[pn], qq[qn];
	int status = CCERR_PARAMETER;
	if (!ccn_read_uint(en, ee, expLen, exp) && !ccn_read_uint(pn, pp, pLen, p) && !ccn_read_uint(qn, qq, qLen, q))
		status = make_key(key, en, ee, pn, pp, qn, qq);
	cc_clear(sizeof pp, pp);
	cc_clear(sizeof qq, qq);
	return status;
}

int ccrsa_make_pub(ccrsa_pub_ctx_t key, size_t expLen, const void* exp, size_t modLen, const void* mod)
{
	const uint8_t *m = mod, *e = exp;

	while (modLen > 0 && *m == 0)
		m++, modLen--;
	while (expLen > 0 && *e == 0)
		e++, expLen--;

	const cc_size n = ccn_nof_size(modLen);
	if (n == 0 || expLen == 0 || n > ccrsa_ctx_n(key) || n > MAX_MODULUS_UNITS || expLen > modLen)
		return CCERR_PARAMETER;

	cc_unit mm[n], ee[n];
	if (ccn_read_uint(n, mm, modLen, m) || ccn_read_uint(n, ee, expLen, e))
		return CCERR_PARAMETER;
	ccrsa_ctx_n(key) = n;
	return ccrsa_init_pub(key, mm, ee);
}

// ---- DER ---------------------------------------------------------------------------------------------------------------

// The next INTEGER of the sequence, without the zero octets in front of it. NULL if there is none or it is negative.
static const uint8_t *next_integer(const uint8_t **der, const uint8_t *end, size_t *length)
{
	if (*der == NULL)
		return NULL;

	const uint8_t *body = ccder_decode_tl(CCDER_INTEGER, length, *der, end);
	if (body == NULL || *length == 0 || (body[0] & 0x80))
	{
		*der = NULL;
		return NULL;
	}
	*der = body + *length;
	while (*length > 0 && *body == 0)
		body++, (*length)--;
	return body;
}

// Version 0, the one with two primes.
static const uint8_t *private_key_numbers(const uint8_t *der, const uint8_t *der_end, const uint8_t **end)
{
	size_t length;

	der = ccder_decode_sequence_tl(end, der, der_end);
	if (der == NULL || next_integer(&der, *end, &length) == NULL || length != 0)
		return NULL;
	return der;
}

cc_size ccder_decode_rsa_priv_n(const uint8_t *der, const uint8_t *der_end)
{
	const uint8_t *end;
	size_t length;

	der = private_key_numbers(der, der_end, &end);
	if (next_integer(&der, end, &length) == NULL)
		return 0;
	const cc_size n = ccn_nof_size(length);
	return n > MAX_MODULUS_UNITS ? 0 : n;
}

const uint8_t *ccder_decode_rsa_priv(const ccrsa_full_ctx_t key, const uint8_t *der, const uint8_t *der_end)
{
	enum { MODULUS, PUBLIC, PRIVATE, P, Q, DP, DQ, QINV, COUNT };
	const uint8_t *end, *body[COUNT];
	size_t length[COUNT];
	const cc_size capacity = ccrsa_ctx_n(key);

	der = private_key_numbers(der, der_end, &end);
	for (int i = 0; i < COUNT; i++)
	{
		body[i] = next_integer(&der, end, &length[i]);
		if (body[i] == NULL || ccn_nof_size(length[i]) > capacity)
			return NULL;
	}
	if (der != end)
		return NULL;

	cc_unit number[COUNT][capacity];
	const uint8_t *result = NULL;
	for (int i = 0; i < COUNT; i++)
	{
		ccn_zero(capacity, number[i]);
		if (ccn_read_uint(capacity, number[i], length[i], body[i]))
			goto out;
	}

	if (set_primes(key, capacity, number[PUBLIC], capacity, number[P], capacity, number[Q]))
		goto out;

	const cc_size n = ccrsa_ctx_n(key), h = CCZP_T_ZP(ccrsa_ctx_private_zp(key))->n;
	const cc_unit *p = zp_prime(ccrsa_ctx_private_zp(key)), *q = zp_prime(ccrsa_ctx_private_zq(key));
	if (ccn_n(capacity, number[MODULUS]) != n || ccn_cmp(n, number[MODULUS], ccrsa_ctx_m(key)) != 0
		|| ccn_cmp(n, number[PRIVATE], ccrsa_ctx_m(key)) >= 0
		|| ccn_n(capacity, number[PRIVATE]) > n || ccn_n(capacity, number[DP]) > h
		|| ccn_n(capacity, number[DQ]) > h || ccn_n(capacity, number[QINV]) > h
		|| ccn_cmp(h, number[DP], p) >= 0 || ccn_cmp(h, number[DQ], q) >= 0 || ccn_cmp(h, number[QINV], p) >= 0)
		goto out;

	ccn_set(n, ccrsa_ctx_d(key), number[PRIVATE]);
	ccn_set(h, ccrsa_ctx_private_dp(key), number[DP]);
	ccn_set(h, ccrsa_ctx_private_dq(key), number[DQ]);
	ccn_set(h, ccrsa_ctx_private_qinv(key), number[QINV]);
	result = der;
out:
	cc_clear(sizeof number, number);
	return result;
}

static size_t private_numbers_size(const ccrsa_full_ctx_t key)
{
	const cc_size n = ccrsa_ctx_n(key), h = CCZP_T_ZP(ccrsa_ctx_private_zp(key))->n;
	const cc_unit version = 0;

	return ccder_sizeof_integer(1, &version)
		+ ccder_sizeof_integer(n, ccrsa_ctx_m(key))
		+ ccder_sizeof_integer(n, ccrsa_ctx_e(key))
		+ ccder_sizeof_integer(n, ccrsa_ctx_d(key))
		+ ccder_sizeof_integer(h, zp_prime(ccrsa_ctx_private_zp(key)))
		+ ccder_sizeof_integer(h, zp_prime(ccrsa_ctx_private_zq(key)))
		+ ccder_sizeof_integer(h, ccrsa_ctx_private_dp(key))
		+ ccder_sizeof_integer(h, ccrsa_ctx_private_dq(key))
		+ ccder_sizeof_integer(h, ccrsa_ctx_private_qinv(key));
}

size_t ccder_encode_rsa_priv_size(const ccrsa_full_ctx_t key)
{
	return ccder_sizeof(CCDER_CONSTRUCTED_SEQUENCE, private_numbers_size(key));
}

uint8_t *ccder_encode_rsa_priv(const ccrsa_full_ctx_t key, const uint8_t *der, uint8_t *der_end)
{
	if (der_end < der || (size_t)(der_end - der) < ccder_encode_rsa_priv_size(key))
		return NULL;

	const cc_size n = ccrsa_ctx_n(key), h = CCZP_T_ZP(ccrsa_ctx_private_zp(key))->n;
	const cc_unit version = 0;
	uint8_t *at = der_end;

	at = ccder_encode_integer(h, ccrsa_ctx_private_qinv(key), der, at);
	at = ccder_encode_integer(h, ccrsa_ctx_private_dq(key), der, at);
	at = ccder_encode_integer(h, ccrsa_ctx_private_dp(key), der, at);
	at = ccder_encode_integer(h, zp_prime(ccrsa_ctx_private_zq(key)), der, at);
	at = ccder_encode_integer(h, zp_prime(ccrsa_ctx_private_zp(key)), der, at);
	at = ccder_encode_integer(n, ccrsa_ctx_d(key), der, at);
	at = ccder_encode_integer(n, ccrsa_ctx_e(key), der, at);
	at = ccder_encode_integer(n, ccrsa_ctx_m(key), der, at);
	at = ccder_encode_integer(1, &version, der, at);
	return ccder_encode_tl(CCDER_CONSTRUCTED_SEQUENCE, der_end - at, der, at);
}

static size_t public_numbers_size(const ccrsa_pub_ctx_t key)
{
	return ccder_sizeof_integer(ccrsa_ctx_n(key), ccrsa_ctx_m(key)) + ccder_sizeof_integer(ccrsa_ctx_n(key), ccrsa_ctx_e(key));
}

size_t ccder_encode_rsa_pub_size(const ccrsa_pub_ctx_t key)
{
	return ccder_sizeof(CCDER_CONSTRUCTED_SEQUENCE, public_numbers_size(key));
}

int ccrsa_export_pub(const ccrsa_pub_ctx_t key, size_t out_len, uint8_t *out)
{
	const size_t size = ccder_encode_rsa_pub_size(key);
	if (out_len < size)
		return CCERR_PARAMETER;

	uint8_t *end = out + size, *at = end;
	at = ccder_encode_integer(ccrsa_ctx_n(key), ccrsa_ctx_e(key), out, at);
	at = ccder_encode_integer(ccrsa_ctx_n(key), ccrsa_ctx_m(key), out, at);
	at = ccder_encode_tl(CCDER_CONSTRUCTED_SEQUENCE, end - at, out, at);
	return at == out ? CCERR_OK : CCERR_INTERNAL;
}

// ---- the private operation ----------------------------------------------------------------------------------------------

/*
 * out = in^d mod m, for in < m; both are ccrsa_ctx_n(key) units and may be the same. The result is checked with the
 * public key before it leaves: a wrong half of the CRT computation gives the factors of m away (D. Boneh, R. DeMillo,
 * R. Lipton, "On the Importance of Checking Cryptographic Protocols for Faults", 1997).
 */
int ccrsa_priv_crypt(ccrsa_full_ctx_t key, cc_unit *out, const cc_unit *in)
{
	const cc_size n = ccrsa_ctx_n(key), h = CCZP_T_ZP(ccrsa_ctx_private_zp(key))->n;
	const cc_unit *m = ccrsa_ctx_m(key), *e = ccrsa_ctx_e(key);
	const cc_unit *p = zp_prime(ccrsa_ctx_private_zp(key)), *q = zp_prime(ccrsa_ctx_private_zq(key));

	if (!dbn_less(n, in, m))
		return CCERR_PARAMETER;

	cc_unit input[n], check[n], reduced[h], m1[h], m2[h], difference[h], product[2 * h], result[2 * h], padded[n];
	int status = CCERR_INTERNAL;

	ccn_set(n, input, in);
	dbn_divrem(n, NULL, h, reduced, input, p);
	if (dbn_modexp(h, m1, reduced, h, ccrsa_ctx_private_dp(key), p))
		goto out;
	dbn_divrem(n, NULL, h, reduced, input, q);
	if (dbn_modexp(h, m2, reduced, h, ccrsa_ctx_private_dq(key), q))
		goto out;

	// (m1 - m2) * qinv mod p
	dbn_divrem(h, NULL, h, reduced, m2, p);
	const cc_unit negative = 0 - dbn_sub(h, difference, m1, reduced);
	for (cc_size i = 0; i < h; i++)
		reduced[i] = p[i] & negative;
	dbn_add(h, difference, difference, reduced);
	ccn_mul(h, product, difference, ccrsa_ctx_private_qinv(key));
	dbn_divrem(2 * h, NULL, h, difference, product, p);

	// m2 + q * that
	ccn_mul(h, result, difference, q);
	copy_padded(2 * h, product, h, m2);
	dbn_add(2 * h, result, result, product);

	// 2 * h can be one unit less or some more than n
	ccn_zero(n, padded);
	ccn_set(2 * h < n ? 2 * h : n, padded, result);
	if (dbn_modexp(n, check, padded, ccn_n(n, e), e, m) == 0 && dbn_equal(n, check, input))
	{
		ccn_set(n, out, padded);
		status = CCERR_OK;
	}
out:
	if (status)
		ccn_zero(n, out);
	cc_clear(sizeof input, input);
	cc_clear(sizeof reduced, reduced);
	cc_clear(sizeof m1, m1);
	cc_clear(sizeof m2, m2);
	cc_clear(sizeof difference, difference);
	cc_clear(sizeof product, product);
	cc_clear(sizeof result, result);
	cc_clear(sizeof padded, padded);
	return status;
}

// Signs an encoded message of ccrsa_block_size() octets.
static int sign_encoded(ccrsa_full_ctx_t key, size_t size, const uint8_t *em, size_t *sig_len, uint8_t *sig)
{
	const cc_size n = ccrsa_ctx_n(key);
	cc_unit s[n];

	if (ccn_read_uint(n, s, size, em))
		return CCERR_PARAMETER;
	const int status = ccrsa_priv_crypt(key, s, s);
	if (status)
		return status;
	ccn_write_uint(n, s, size, sig);
	*sig_len = size;
	return CCERR_OK;
}

int ccrsa_sign_pkcs1v15(ccrsa_full_ctx_t key, const uint8_t *oid,
                        size_t digest_len, const uint8_t *digest,
                        size_t *sig_len, uint8_t *sig)
{
	const size_t size = ccrsa_block_size(ccrsa_ctx_public(key));
	uint8_t em[size];

	if (*sig_len < size || ccrsa_emsa_pkcs1v15_encode(size, em, digest_len, digest, oid))
		return CCERR_PARAMETER;
	return sign_encoded(key, size, em, sig_len, sig);
}

int ccrsa_sign_pss(ccrsa_full_ctx_t key, const struct ccdigest_info* di1, const struct ccdigest_info* di2, size_t saltLen, struct ccrng_state* rng, size_t hashLen, const void* hash, size_t* signedDataLen, void* signedData)
{
	const size_t bits = ccn_bitlen(ccrsa_ctx_n(key), ccrsa_ctx_m(key)) - 1;
	const size_t size = ccrsa_block_size(ccrsa_ctx_public(key)), em_len = (bits + 7) / 8;

	if (*signedDataLen < size || saltLen > em_len)
		return CCERR_PARAMETER;

	uint8_t em[size], salt[saltLen + 1];
	em[0] = 0;
	if (saltLen > 0 && ccrng_generate(rng, saltLen, salt))
		return CCERR_INTERNAL;
	const int status = ccrsa_emsa_pss_encode(di1, di2, saltLen, salt, hashLen, hash, bits, em + (size - em_len));
	if (status)
		return status;
	return sign_encoded(key, size, em, signedDataLen, signedData);
}

int ccrsa_verify_pss(ccrsa_pub_ctx_t key, const struct ccdigest_info* di1, const struct ccdigest_info* di2, size_t hashLen, const void* hash, size_t signedDataLen, const void* signedData, size_t saltLen, bool* valid)
{
	cc_fault_canary_t canary;
	const int status = ccrsa_verify_pss_digest(key, di1, di2, hashLen, hash, signedDataLen, signedData, saltLen, canary);

	*valid = status == CCERR_VALID_SIGNATURE;
	return status == CCERR_INVALID_SIGNATURE ? CCERR_OK : status;
}

// ---- generation ---------------------------------------------------------------------------------------------------------

#define SMALL_PRIME_LIMIT 2048

static bool has_small_factor(cc_size n, const cc_unit *x)
{
	uint8_t composite[SMALL_PRIME_LIMIT] = { 0 };

	for (uint32_t prime = 3; prime < SMALL_PRIME_LIMIT; prime += 2)
	{
		if (composite[prime])
			continue;
		for (uint32_t i = prime * prime; i < SMALL_PRIME_LIMIT; i += 2 * prime)
			composite[i] = 1;

		uint32_t rest = 0;
		for (cc_size i = n; i-- > 0;)
		{
			for (int shift = CCN_UNIT_BITS - 16; shift >= 0; shift -= 16)
				rest = ((rest << 16) | ((x[i] >> shift) & 0xffff)) % prime;
		}
		if (rest == 0)
			return true;
	}
	return false;
}

// Miller-Rabin rounds for a random candidate (FIPS 186-4 table C.3); below its sizes, enough for any number.
static int miller_rabin_rounds(size_t bits)
{
	return bits >= 1536 ? 4 : bits >= 1024 ? 5 : bits >= 512 ? 7 : 56;
}

// 1: w is probably a prime, 0: it is not, negative: an error
static int is_probable_prime(cc_size n, const cc_unit *w, size_t bits, struct ccrng_state *rng)
{
	cc_unit w1[n], m[n], b[n], z[n];
	const cc_unit two = 2;
	int result = CCERR_INTERNAL;

	ccn_sub1(n, w1, w, 1);
	const size_t a = ccn_trailing_zeros(n, w1);
	ccn_shift_right_multi(n, m, w1, a);

	for (int round = miller_rabin_rounds(bits); round > 0; round--)
	{
		do
		{
			ccn_zero(n, b);
			if (ccn_random_bits(bits, b, rng))
				goto out;
		} while (ccn_bitlen(n, b) < 2 || !dbn_less(n, b, w1));

		if (dbn_modexp(n, z, b, n, m, w))
			goto out;
		if ((ccn_bitlen(n, z) == 1) || dbn_equal(n, z, w1))
			continue;

		size_t j;
		for (j = 1; j < a; j++)
		{
			if (dbn_modexp(n, z, z, 1, &two, w))
				goto out;
			if (dbn_equal(n, z, w1))
				break;
		}
		if (j == a)
		{
			result = 0;
			goto out;
		}
	}
	result = 1;
out:
	cc_clear(sizeof w1, w1);
	cc_clear(sizeof m, m);
	cc_clear(sizeof b, b);
	cc_clear(sizeof z, z);
	return result;
}

// A random prime of exactly `bits` bits whose two top bits are set, so that the product of two of them has all its bits.
static int random_prime(size_t bits, cc_size n, cc_unit *r, cc_size en, const cc_unit *e, struct ccrng_state *rng, struct ccrng_state *rng_mr)
{
	cc_unit r1[n], x[en], unused[en];
	int status = CCERR_INTERNAL;

	// a source that repeats itself must not keep this here for ever (B.3.3 step 4.7: at most 5 * bits candidates)
	for (size_t candidate = 0; candidate < 5 * bits; candidate++)
	{
		ccn_zero(n, r);
		if (ccn_random_bits(bits, r, rng))
			break;
		ccn_set_bit(r, bits - 1, 1);
		ccn_set_bit(r, bits - 2, 1);
		ccn_set_bit(r, 0, 1);

		if (has_small_factor(n, r))
			continue;
		ccn_sub1(n, r1, r, 1);
		dbn_divrem(n, NULL, en, x, r1, e);
		if (inverse(en, unused, x, e)) // gcd(r - 1, e) != 1
			continue;
		const int prime = is_probable_prime(n, r, bits, rng_mr);
		if (prime == 0)
			continue;
		if (prime > 0)
			status = CCERR_OK;
		break;
	}
	cc_clear(sizeof r1, r1);
	cc_clear(sizeof x, x);
	cc_clear(sizeof unused, unused);
	return status;
}

int ccrsa_generate_fips186_key(unsigned long nbits, ccrsa_full_ctx_t fk,
                               size_t e_size, const void *eBytes,
                               struct ccrng_state *rng1, struct ccrng_state *rng2)
{
	const uint8_t *e_octets = eBytes;
	while (e_size > 0 && *e_octets == 0)
		e_octets++, e_size--;

	const cc_size n = ccn_nof(nbits), en = ccn_nof_size(e_size);
	const size_t p_bits = (nbits + 1) / 2, q_bits = nbits - p_bits;
	const cc_size h = ccn_nof(p_bits);

	if (nbits < MIN_GENERATED_BITS || n > MAX_MODULUS_UNITS || en == 0 || e_size * 8 >= q_bits)
		return CCERR_PARAMETER;

	cc_unit e[en], p[h], q[h], difference[h];
	if (ccn_read_uint(en, e, e_size, e_octets) || !(e[0] & 1) || ccn_bitlen(en, e) < 2)
		return CCERR_PARAMETER;

	int status;
	do
	{
		status = random_prime(p_bits, h, p, en, e, rng1, rng2);
		if (status == CCERR_OK)
			status = random_prime(q_bits, h, q, en, e, rng1, rng2);
		if (status)
			break;
		// B.3.1: |p - q| > 2^(nbits / 2 - 100)
		ccn_abs(h, difference, p, q);
		if (ccn_bitlen(h, difference) <= p_bits - 100)
			continue;
		ccrsa_ctx_n(fk) = n;
		status = make_key(fk, en, e, h, p, h, q);
		// and d > 2^(nbits / 2)
	} while (status == CCERR_OK && ccn_bitlen(n, ccrsa_ctx_d(fk)) <= p_bits);

	cc_clear(sizeof p, p);
	cc_clear(sizeof q, q);
	cc_clear(sizeof difference, difference);
	return status;
}

int ccrsa_generate_key(unsigned long nbits, ccrsa_full_ctx_t rsa_ctx,
                       size_t e_size, const void *e, struct ccrng_state *rng)
{
	return ccrsa_generate_fips186_key(nbits, rsa_ctx, e_size, e, rng, rng);
}

/*
 * The primes from the exponents (NIST SP 800-56B revision 2, appendix C.1): e * d - 1 = r * 2^t is a multiple of the order
 * of every g, so squaring g^r meets 1 within t steps, and for half of the g it gets there from a root of 1 that is neither
 * 1 nor -1 and shares one prime with the modulus.
 */
int ccrsa_recover_priv(ccrsa_full_ctx_t key, size_t modulus_length, const uint8_t *modulus, size_t e_length, const uint8_t *e,
                       size_t d_length, const uint8_t *d, struct ccrng_state *rng)
{
	const cc_unit two = 2;
	while (modulus_length > 0 && *modulus == 0)
		modulus++, modulus_length--;
	const cc_size n = ccn_nof_size(modulus_length);
	if (n == 0 || n > MAX_MODULUS_UNITS)
		return CCERR_PARAMETER;

	cc_unit m[n], m1[n], en[n], dn[n], g[n], y[n], x[n], p[n], q[n], k[2 * n], r[2 * n];
	int status = CCERR_PARAMETER;
	if (ccn_read_uint(n, m, modulus_length, modulus) || ccn_read_uint(n, en, e_length, e) || ccn_read_uint(n, dn, d_length, d) ||
	    !(m[0] & 1) || ccn_bitlen(n, m) < 2)
		goto out;

	ccn_sub1(n, m1, m, 1);
	ccn_mul(n, k, en, dn);
	if (!(k[0] & 1) || ccn_bitlen(2 * n, k) < 2)
		goto out;
	ccn_sub1(2 * n, k, k, 1);
	const size_t t = ccn_trailing_zeros(2 * n, k);
	ccn_shift_right_multi(2 * n, r, k, t);

	for (int attempt = 0; attempt < 100; attempt++)
	{
		do
		{
			ccn_zero(n, g);
			if (ccn_random_bits(ccn_bitlen(n, m), g, rng))
			{
				status = CCERR_INTERNAL;
				goto out;
			}
		} while (ccn_bitlen(n, g) < 2 || !dbn_less(n, g, m1));

		if (dbn_modexp(n, y, g, 2 * n, r, m))
			goto out;
		if (ccn_bitlen(n, y) == 1 || dbn_equal(n, y, m1))
			continue;

		size_t j;
		for (j = 0; j < t; j++)
		{
			if (dbn_modexp(n, x, y, 1, &two, m))
				goto out;
			if (ccn_bitlen(n, x) == 1 || dbn_equal(n, x, m1))
				break;
			ccn_set(n, y, x);
		}
		// g^(e * d - 1) is not 1: these exponents do not belong to this modulus
		if (j == t)
			goto out;
		if (dbn_equal(n, x, m1))
			continue;

		ccn_sub1(n, y, y, 1);
		ccn_gcd(n, p, y, m);
		dbn_divrem(n, q, n, x, m, p);
		if (!dbn_is_zero(n, x) || ccn_bitlen(n, p) < 2 || ccn_bitlen(n, q) < 2)
			goto out;

		const cc_unit *large = ccn_cmp(n, p, q) > 0 ? p : q, *small = large == p ? q : p;
		uint8_t bytes[2][modulus_length];
		const size_t large_size = ccn_write_uint_size(n, large), small_size = ccn_write_uint_size(n, small);
		ccn_write_uint(n, large, large_size, bytes[0]);
		ccn_write_uint(n, small, small_size, bytes[1]);
		status = ccrsa_make_priv(key, e_length, e, large_size, bytes[0], small_size, bytes[1]);
		cc_clear(sizeof bytes, bytes);
		break;
	}
out:
	cc_clear(sizeof dn, dn);
	cc_clear(sizeof g, g);
	cc_clear(sizeof y, y);
	cc_clear(sizeof x, x);
	cc_clear(sizeof p, p);
	cc_clear(sizeof q, q);
	cc_clear(sizeof k, k);
	cc_clear(sizeof r, r);
	return status;
}
