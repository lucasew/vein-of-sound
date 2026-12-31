#ifndef VEIN_SECURITY_MIN_H
#define VEIN_SECURITY_MIN_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>

typedef int32_t OSStatus;
#define noErr 0
typedef struct __SecCertificate *SecCertificateRef;
typedef struct __SecIdentity *SecIdentityRef;
typedef struct __SecKey *SecKeyRef;
typedef struct __SecTrust *SecTrustRef;

typedef enum {
    errSSLWouldBlock = -9803,
    errSSLClosedGraceful = -9805,
    errSSLClosedAbort = -9806,
    errSSLXCertChainInvalid = -9807,
    errSSLBadCert = -9808,
    errSSLClosedNoNotify = -9816,
    errSSLPeerAuthCompleted = -9841,
    errSSLServerAuthCompleted = -9841
} VeinSslError;

typedef enum {
    kSecTrustResultInvalid = 0,
    kSecTrustResultProceed = 1,
    kSecTrustResultConfirm = 2,
    kSecTrustResultDeny = 3,
    kSecTrustResultUnspecified = 4,
    kSecTrustResultRecoverableTrustFailure = 5,
    kSecTrustResultFatalTrustFailure = 6,
    kSecTrustResultOtherError = 7
} SecTrustResultType;

typedef uint32_t SecExternalFormat;
typedef uint32_t SecExternalItemType;
#define kSecFormatPEMSequence 12u
#define kSecItemTypeAggregate 5u

OSStatus SecItemImport(CFDataRef importedData, CFStringRef filenameOrExtension, SecExternalFormat *format, SecExternalItemType *itemType, uint32_t flags, const void *keyParams, const void *importKeychain, CFArrayRef *outArray);
SecIdentityRef SecIdentityCreate(CFAllocatorRef allocator, SecCertificateRef certificate, SecKeyRef privateKey);
OSStatus SecTrustSetAnchorCertificates(SecTrustRef trust, CFArrayRef anchorCertificates);
OSStatus SecTrustEvaluate(SecTrustRef trust, SecTrustResultType *result);

#endif
