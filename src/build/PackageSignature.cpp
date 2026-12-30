#include "PackageSignature.h"

#include <CommonCrypto/CommonDigest.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <strings.h>
#include <unistd.h>
#include <vector>

#include "Package.h"

namespace
{
	template <typename T> class Ref
	{
	public:
		Ref(T value = nullptr) : m_value(value) {}
		~Ref() { if (m_value != nullptr) CFRelease(m_value); }
		Ref(const Ref&) = delete;
		Ref& operator=(const Ref&) = delete;
		operator T() const { return m_value; }
		T* out() { return &m_value; }
	private:
		T m_value;
	};
}

static std::string text(CFStringRef string)
{
	if (string == nullptr)
		return "";
	std::vector<char> buffer(CFStringGetMaximumSizeForEncoding(CFStringGetLength(string), kCFStringEncodingUTF8) + 1);
	return CFStringGetCString(string, buffer.data(), buffer.size(), kCFStringEncodingUTF8) ? buffer.data() : "";
}

static std::string statusText(OSStatus status)
{
	Ref<CFStringRef> message(SecCopyErrorMessageString(status, nullptr));
	return text(message);
}

static std::string commonName(SecCertificateRef certificate)
{
	Ref<CFStringRef> name;
	return SecCertificateCopyCommonName(certificate, name.out()) == errSecSuccess ? text(name) : "";
}

static std::string sha1(SecCertificateRef certificate)
{
	Ref<CFDataRef> der(SecCertificateCopyData(certificate));
	uint8_t digest[CC_SHA1_DIGEST_LENGTH];
	char hex[2 * CC_SHA1_DIGEST_LENGTH + 1];
	CC_SHA1(CFDataGetBytePtr(der), CC_LONG(CFDataGetLength(der)), digest);
	for (int i = 0; i < CC_SHA1_DIGEST_LENGTH; i++)
		snprintf(hex + 2 * i, 3, "%02x", digest[i]);
	return hex;
}

std::unique_ptr<SigningIdentity> SigningOptions::identity(const char* program, const char* what, bool quiet) const
{
	if (name.empty())
		return nullptr;
	std::unique_ptr<SigningIdentity> identity(new SigningIdentity(name, keychain, intermediates));
	if (!quiet)
		printf("%s: Signing %s with identity \"%s\"%s\n", program, what, identity->certificateName().c_str(), keychain.empty() ? "" : (" from keychain " + keychain).c_str());
	return identity;
}

SigningIdentity::SigningIdentity(const std::string& name, const std::string& keychain, const std::vector<std::string>& intermediates)
	: m_identity(nullptr), m_certificate(nullptr), m_key(nullptr), m_chain(nullptr)
{
	Ref<CFMutableDictionaryRef> query(CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
	CFDictionarySetValue(query, kSecClass, kSecClassIdentity);
	CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitAll);
	CFDictionarySetValue(query, kSecReturnRef, kCFBooleanTrue);
	if (!keychain.empty())
	{
		Ref<SecKeychainRef> opened;
		const OSStatus status = SecKeychainOpen(keychain.c_str(), opened.out());
		if (status != errSecSuccess)
			throw std::runtime_error(keychain + ": " + statusText(status));
		const void* keychains[] = { SecKeychainRef(opened) };
		Ref<CFArrayRef> list(CFArrayCreate(nullptr, keychains, 1, &kCFTypeArrayCallBacks));
		CFDictionarySetValue(query, kSecMatchSearchList, list);
	}

	Ref<CFTypeRef> found;
	const OSStatus status = SecItemCopyMatching(query, found.out());
	if (status != errSecSuccess && status != errSecItemNotFound)
		throw std::runtime_error("cannot search for the signing identity " + name + ": " + statusText(status));
	int best = 0;
	bool ambiguous = false;
	for (CFIndex i = 0; status == errSecSuccess && i < CFArrayGetCount(CFArrayRef(CFTypeRef(found))); i++)
	{
		SecIdentityRef identity = SecIdentityRef(CFArrayGetValueAtIndex(CFArrayRef(CFTypeRef(found)), i));
		SecCertificateRef certificate = nullptr;
		if (SecIdentityCopyCertificate(identity, &certificate) != errSecSuccess)
			continue;
		const std::string subject = commonName(certificate);
		const int match = subject == name || strcasecmp(sha1(certificate).c_str(), name.c_str()) == 0 ? 2 : subject.find(name) != std::string::npos ? 1 : 0;
		if (match > best)
		{
			if (m_certificate != nullptr)
				CFRelease(m_certificate);
			m_certificate = certificate;
			m_identity = identity;
			best = match;
			ambiguous = false;
			continue;
		}
		ambiguous = ambiguous || (match != 0 && match == best && !CFEqual(certificate, m_certificate));
		CFRelease(certificate);
	}
	if (m_identity != nullptr)
		CFRetain(m_identity);
	if (m_identity == nullptr || ambiguous || SecIdentityCopyPrivateKey(m_identity, &m_key) != errSecSuccess)
	{
		const std::string reason = m_identity == nullptr ? "Could not find appropriate signing identity for \"" + name + "\"" :
			ambiguous ? "More than one signing identity matches \"" + name + "\"" : "The private key of \"" + name + "\" cannot be used";
		if (m_certificate != nullptr)
			CFRelease(m_certificate);
		if (m_identity != nullptr)
			CFRelease(m_identity);
		throw std::runtime_error(reason);
	}

	// the certificates up to the root, if they are known, so that others can check them
	m_chain = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
	CFArrayAppendValue(m_chain, m_certificate);
	Ref<SecPolicyRef> policy(SecPolicyCreateBasicX509());
	Ref<SecTrustRef> trust;
	if (SecTrustCreateWithCertificates(m_certificate, policy, trust.out()) == errSecSuccess)
	{
		SecTrustEvaluateWithError(trust, nullptr);
		Ref<CFArrayRef> chain(SecTrustCopyCertificateChain(trust));
		for (CFIndex i = 1; chain != nullptr && i < CFArrayGetCount(chain); i++)
			CFArrayAppendValue(m_chain, CFArrayGetValueAtIndex(chain, i));
	}
	CFDictionarySetValue(query, kSecClass, kSecClassCertificate);
	Ref<CFTypeRef> known;
	if (!intermediates.empty())
		SecItemCopyMatching(query, known.out());
	for (const std::string& wanted : intermediates)
	{
		bool present = false;
		for (CFIndex i = 0; known != nullptr && !present && i < CFArrayGetCount(CFArrayRef(CFTypeRef(known))); i++)
		{
			SecCertificateRef certificate = SecCertificateRef(CFArrayGetValueAtIndex(CFArrayRef(CFTypeRef(known)), i));
			present = commonName(certificate) == wanted;
			if (present && !CFArrayContainsValue(m_chain, CFRangeMake(0, CFArrayGetCount(m_chain)), certificate))
				CFArrayAppendValue(m_chain, certificate);
		}
		if (!present)
			throw std::runtime_error("Could not find a certificate with the name \"" + wanted + "\"");
	}
}

SigningIdentity::~SigningIdentity()
{
	CFRelease(m_chain);
	CFRelease(m_key);
	CFRelease(m_certificate);
	CFRelease(m_identity);
}

std::string SigningIdentity::certificateName() const
{
	return commonName(m_certificate);
}

int32_t SigningIdentity::signDigest(xar_signature_t, void* context, uint8_t* data, uint32_t length, uint8_t** result, uint32_t* resultLength)
{
	const SigningIdentity* self = static_cast<const SigningIdentity*>(context);
	Ref<CFDataRef> digest(CFDataCreate(nullptr, data, length));
	Ref<CFErrorRef> error;
	Ref<CFDataRef> signature(SecKeyCreateSignature(self->m_key, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1, digest, error.out()));
	if (signature == nullptr)
		return -1;
	*resultLength = uint32_t(CFDataGetLength(signature));
	*result = static_cast<uint8_t*>(malloc(*resultLength)); // libxar frees it
	if (*result == nullptr)
		return -1;
	memcpy(*result, CFDataGetBytePtr(signature), *resultLength);
	return 0;
}

void SigningIdentity::sign(xar_t archive) const
{
	// An RSA signature of the SHA-1 of the table of contents, which has the checksums of all files: what the xar format has for signatures
	xar_opt_set(archive, XAR_OPT_TOCCKSUM, XAR_OPT_VAL_SHA1);
	xar_signature_t signature = xar_signature_new(archive, "RSA", int32_t(SecKeyGetBlockSize(m_key)), signDigest, const_cast<SigningIdentity*>(this));
	if (signature == nullptr)
		throw std::runtime_error("cannot add a signature to the package");
	for (CFIndex i = 0; i < CFArrayGetCount(m_chain); i++)
	{
		Ref<CFDataRef> der(SecCertificateCopyData(SecCertificateRef(CFArrayGetValueAtIndex(m_chain, i))));
		xar_signature_add_x509certificate(signature, CFDataGetBytePtr(der), uint32_t(CFDataGetLength(der)));
	}
}

/* ---- checking ---- */

static void printCertificate(SecCertificateRef certificate, CFIndex number)
{
	printf("    %ld. %s\n", number, commonName(certificate).c_str());

	const void* keys[] = { kSecOIDX509V1ValidityNotAfter };
	Ref<CFArrayRef> wanted(CFArrayCreate(nullptr, keys, 1, &kCFTypeArrayCallBacks));
	Ref<CFDictionaryRef> values(SecCertificateCopyValues(certificate, wanted, nullptr));
	CFDictionaryRef expiry = values != nullptr ? CFDictionaryRef(CFDictionaryGetValue(values, kSecOIDX509V1ValidityNotAfter)) : nullptr;
	CFNumberRef seconds = expiry != nullptr ? CFNumberRef(CFDictionaryGetValue(expiry, kSecPropertyKeyValue)) : nullptr;
	double value;
	if (seconds != nullptr && CFNumberGetValue(seconds, kCFNumberDoubleType, &value))
	{
		const time_t time = time_t(value + kCFAbsoluteTimeIntervalSince1970);
		struct tm fields;
		char date[64];
		gmtime_r(&time, &fields);
		strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S +0000", &fields);
		printf("       Expires: %s\n", date);
	}

	Ref<CFDataRef> der(SecCertificateCopyData(certificate));
	uint8_t digest[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256(CFDataGetBytePtr(der), CC_LONG(CFDataGetLength(der)), digest);
	printf("       SHA256 Fingerprint:");
	for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++)
		printf("%s%02X%s", i % 16 == 0 ? "\n           " : "", digest[i], i % 16 == 15 ? "" : " ");
	printf("\n");
}

// The extension that marks a Developer ID certificate for installer packages (section 4.11.4 of Apple's Developer ID certification practice statement)
static bool isDeveloperIdInstaller(SecCertificateRef certificate)
{
	const void* keys[] = { CFSTR("1.2.840.113635.100.6.1.14") };
	Ref<CFArrayRef> wanted(CFArrayCreate(nullptr, keys, 1, &kCFTypeArrayCallBacks));
	Ref<CFDictionaryRef> values(SecCertificateCopyValues(certificate, wanted, nullptr));
	return values != nullptr && CFDictionaryContainsKey(values, keys[0]);
}

// QUIRK: the output and the exit status 1 for a package without a signature are not documented. Evidence: the output that projects have in their
// installation instructions and checks. The exit status 0 for a certificate that is not trusted has none, it follows the manual page, which
// calls validity and trust two things. Test: tests/package-tools.sh.
bool checkPackageSignature(const std::string& path)
{
	if (access(path.c_str(), R_OK) != 0)
		failWithErrno(path);
	std::unique_ptr<std::remove_pointer<xar_t>::type, int (*)(xar_t)> archive(xar_open(path.c_str(), READ), xar_close);
	if (!archive)
		throw std::runtime_error(path + ": not a flat package, or a damaged one");
	printf("Package \"%s\":\n", path.substr(path.rfind('/') + 1).c_str());

	xar_signature_t signature = xar_signature_first(archive.get());
	while (signature != nullptr && strcmp(xar_signature_type(signature), "RSA") != 0)
		signature = xar_signature_next(signature);
	if (signature == nullptr)
	{
		printf("   Status: no signature\n");
		return false;
	}

	Ref<CFMutableArrayRef> certificates(CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks));
	for (int32_t i = 0; i < xar_signature_get_x509certificate_count(signature); i++)
	{
		const uint8_t* bytes = nullptr;
		uint32_t length = 0;
		if (xar_signature_get_x509certificate_data(signature, i, &bytes, &length) != 0)
			continue;
		Ref<CFDataRef> der(CFDataCreate(nullptr, bytes, length));
		Ref<SecCertificateRef> certificate(SecCertificateCreateWithData(nullptr, der));
		if (certificate != nullptr)
			CFArrayAppendValue(certificates, SecCertificateRef(certificate));
	}

	bool valid = false, trusted = false;
	uint8_t* data = nullptr;
	uint8_t* signedData = nullptr;
	uint32_t length = 0, signedLength = 0;
	off_t offset = 0;
	if (CFArrayGetCount(certificates) != 0 && xar_signature_copy_signed_data(signature, &data, &length, &signedData, &signedLength, &offset) == 0)
	{
		SecCertificateRef leaf = SecCertificateRef(CFArrayGetValueAtIndex(certificates, 0));
		Ref<SecKeyRef> key(SecCertificateCopyKey(leaf));
		Ref<CFDataRef> digest(CFDataCreate(nullptr, data, length)), value(CFDataCreate(nullptr, signedData, signedLength));
		valid = key != nullptr && SecKeyVerifySignature(key, length == CC_SHA1_DIGEST_LENGTH ? kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1 :
			kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, digest, value, nullptr);
		Ref<SecPolicyRef> policy(SecPolicyCreateBasicX509());
		Ref<SecTrustRef> trust;
		if (SecTrustCreateWithCertificates(certificates, policy, trust.out()) == errSecSuccess)
			trusted = SecTrustEvaluateWithError(trust, nullptr);
	}
	free(data);
	free(signedData);

	// The signature is that of the table of contents; the files have to be the ones whose checksums are in there
	xar_iter_t iterator = xar_iter_new();
	for (xar_file_t file = xar_file_first(archive.get(), iterator); valid && file != nullptr; file = xar_file_next(iterator))
	{
		const char* type = nullptr;
		if (xar_prop_get(file, "type", &type) == 0 && type != nullptr && strcmp(type, "file") == 0)
			valid = xar_verify(archive.get(), file) == 0;
	}
	xar_iter_free(iterator);
	if (!valid)
	{
		printf("   Status: invalid signature\n");
		return false;
	}

	printf("   Status: signed by %s\n", !trusted ? "untrusted certificate" : isDeveloperIdInstaller(SecCertificateRef(CFArrayGetValueAtIndex(certificates, 0))) ?
		"a developer certificate issued by Apple for distribution" : "a certificate trusted by macOS");
	printf("   Certificate Chain:\n");
	for (CFIndex i = 0; i < CFArrayGetCount(certificates); i++)
	{
		printCertificate(SecCertificateRef(CFArrayGetValueAtIndex(certificates, i)), i + 1);
		if (i + 1 < CFArrayGetCount(certificates))
			printf("       ------------------------------------------------------------------------\n");
	}
	printf("\n");
	return true;
}
