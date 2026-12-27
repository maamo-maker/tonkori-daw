// macOS only, and free of JUCE on purpose (its names collide with the system headers').
// Generic-password items in the user's login keychain: the AI key, and the token for shared projects.
#include <Security/Security.h>
#include <string>

namespace tonkori::platform
{
    namespace
    {
        CFMutableDictionaryRef item()
        {
            auto q = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue (q, kSecClass, kSecClassGenericPassword);
            CFDictionarySetValue (q, kSecAttrService, CFSTR ("Tonkori DAW AI"));
            CFDictionarySetValue (q, kSecAttrAccount, CFSTR ("anthropic-api-key"));
            return q;
        }
    }

    void keychainRemove()
    {
        auto q = item();
        SecItemDelete (q);
        CFRelease (q);
    }

    bool keychainSave (const std::string& secret)
    {
        keychainRemove();
        if (secret.empty()) return true;
        auto q = item();
        auto data = CFDataCreate (nullptr, (const UInt8*) secret.data(), (CFIndex) secret.size());
        CFDictionarySetValue (q, kSecValueData, data);
        const auto status = SecItemAdd (q, nullptr);
        CFRelease (data);
        CFRelease (q);
        return status == errSecSuccess;
    }

    // other secrets, each under its own name
    namespace
    {
        CFMutableDictionaryRef itemFor (const char* account)
        {
            auto q = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            auto name = CFStringCreateWithCString (nullptr, account, kCFStringEncodingUTF8);
            CFDictionarySetValue (q, kSecClass, kSecClassGenericPassword);
            CFDictionarySetValue (q, kSecAttrService, CFSTR ("Tonkori DAW"));
            CFDictionarySetValue (q, kSecAttrAccount, name);
            CFRelease (name);
            return q;
        }
    }

    bool keychainSaveFor (const char* account, const std::string& secret)
    {
        auto old = itemFor (account);
        SecItemDelete (old);
        CFRelease (old);
        if (secret.empty()) return true;
        auto q = itemFor (account);
        auto data = CFDataCreate (nullptr, (const UInt8*) secret.data(), (CFIndex) secret.size());
        CFDictionarySetValue (q, kSecValueData, data);
        const auto status = SecItemAdd (q, nullptr);
        CFRelease (data);
        CFRelease (q);
        return status == errSecSuccess;
    }

    std::string keychainLoadFor (const char* account)
    {
        auto q = itemFor (account);
        CFDictionarySetValue (q, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue (q, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef found = nullptr;
        std::string secret;
        if (SecItemCopyMatching (q, &found) == errSecSuccess && found != nullptr)
        {
            auto data = (CFDataRef) found;
            secret.assign ((const char*) CFDataGetBytePtr (data), (size_t) CFDataGetLength (data));
            CFRelease (found);
        }
        CFRelease (q);
        return secret;
    }

    std::string keychainLoad()
    {
        auto q = item();
        CFDictionarySetValue (q, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue (q, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef found = nullptr;
        std::string secret;
        if (SecItemCopyMatching (q, &found) == errSecSuccess && found != nullptr)
        {
            auto data = (CFDataRef) found;
            secret.assign ((const char*) CFDataGetBytePtr (data), (size_t) CFDataGetLength (data));
            CFRelease (found);
        }
        CFRelease (q);
        return secret;
    }
}
