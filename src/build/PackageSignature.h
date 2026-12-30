#ifndef PACKAGESIGNATURE_H
#define PACKAGESIGNATURE_H
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <xar/xar.h>

class SigningIdentity;

// The options about signatures that pkgbuild, productbuild and productsign share
struct SigningOptions
{
	std::string name, keychain;
	std::vector<std::string> intermediates;
	// Whether it is one of them, value(...) being called for its argument
	template <typename F> bool parse(const std::string& option, F value)
	{
		if (option == "--sign")
			name = value();
		else if (option == "--keychain")
			keychain = value();
		else if (option == "--cert")
			intermediates.push_back(value());
		else if (option == "--timestamp")
			throw std::runtime_error("--timestamp: trusted timestamps are not supported, use --timestamp=none");
		else if (option != "--timestamp=none")
			return false;
		return true;
	}
	// The identity, or nothing if none was asked for. Says which one it is.
	std::unique_ptr<SigningIdentity> identity(const char* program, const char* what, bool quiet) const;
};

// A certificate with its private key from a keychain, to sign packages with
class SigningIdentity
{
public:
	// name is the common name of the certificate, a part of it, or its SHA-1 in hexadecimal. Without a keychain, those of the search list are looked at.
	// The certificates with the common names in intermediates are put into the signature too.
	SigningIdentity(const std::string& name, const std::string& keychain, const std::vector<std::string>& intermediates);
	~SigningIdentity();
	SigningIdentity(const SigningIdentity&) = delete;
	SigningIdentity& operator=(const SigningIdentity&) = delete;

	std::string certificateName() const;
	// Asks libxar to sign the archive, which is open for writing, when it is closed
	void sign(xar_t archive) const;
private:
	static int32_t signDigest(xar_signature_t signature, void* context, uint8_t* data, uint32_t length, uint8_t** result, uint32_t* resultLength);

	SecIdentityRef m_identity;
	SecCertificateRef m_certificate;
	SecKeyRef m_key;
	CFMutableArrayRef m_chain;
};

// Prints what pkgutil --check-signature does. Whether the package has a valid signature.
bool checkPackageSignature(const std::string& path);

#endif
