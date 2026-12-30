// The digest functions of FreeBSD's libmd that md5.c uses, on top of CommonCrypto
#ifndef DARLING_MD5_DIGEST_H
#define DARLING_MD5_DIGEST_H

#include <CommonCrypto/CommonDigest.h>

static char* digest_hex(const unsigned char* bytes, size_t length, char* out)
{
	static const char digits[] = "0123456789abcdef";

	for (size_t i = 0; i < length; i++)
	{
		out[2 * i] = digits[bytes[i] >> 4];
		out[2 * i + 1] = digits[bytes[i] & 15];
	}
	out[2 * length] = '\0';
	return out;
}

#define DIGEST(prefix, context, cc, length) \
	typedef context prefix##CTX; \
	static void prefix##Init(prefix##CTX* c) \
	{ \
		cc##_Init(c); \
	} \
	static void prefix##Update(prefix##CTX* c, const void* data, size_t size) \
	{ \
		for (size_t part; size > 0; size -= part, data = (const char*) data + part) \
		{ \
			part = size < (1u << 30) ? size : (1u << 30); \
			cc##_Update(c, data, (CC_LONG) part); \
		} \
	} \
	static char* prefix##End(prefix##CTX* c, char* out) \
	{ \
		unsigned char bytes[length]; \
		cc##_Final(bytes, c); \
		return digest_hex(bytes, length, out); \
	} \
	static char* prefix##Data(const void* data, unsigned int size, char* out) \
	{ \
		prefix##CTX c; \
		prefix##Init(&c); \
		prefix##Update(&c, data, size); \
		return prefix##End(&c, out); \
	}

typedef CC_MD5_CTX MD5_CTX;
DIGEST(MD5, CC_MD5_CTX, CC_MD5, CC_MD5_DIGEST_LENGTH)
DIGEST(SHA1_, CC_SHA1_CTX, CC_SHA1, CC_SHA1_DIGEST_LENGTH)
DIGEST(SHA224_, CC_SHA256_CTX, CC_SHA224, CC_SHA224_DIGEST_LENGTH)
DIGEST(SHA256_, CC_SHA256_CTX, CC_SHA256, CC_SHA256_DIGEST_LENGTH)
DIGEST(SHA384_, CC_SHA512_CTX, CC_SHA384, CC_SHA384_DIGEST_LENGTH)
DIGEST(SHA512_, CC_SHA512_CTX, CC_SHA512, CC_SHA512_DIGEST_LENGTH)

#undef DIGEST

#endif
