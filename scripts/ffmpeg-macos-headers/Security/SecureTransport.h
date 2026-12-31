#ifndef VEIN_SECURETRANSPORT_MIN_H
#define VEIN_SECURETRANSPORT_MIN_H

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct SSLContext *SSLContextRef;
typedef const void *SSLConnectionRef;
typedef enum { kSSLServerSide = 0, kSSLClientSide = 1 } SSLProtocolSide;
typedef enum { kSSLStreamType = 0, kSSLDatagramType = 1 } SSLConnectionType;
typedef enum { kSSLSessionOptionBreakOnServerAuth = 0 } SSLSessionOption;
typedef OSStatus (*SSLReadFunc)(SSLConnectionRef connection, void *data, size_t *dataLength);
typedef OSStatus (*SSLWriteFunc)(SSLConnectionRef connection, const void *data, size_t *dataLength);

SSLContextRef SSLCreateContext(CFAllocatorRef alloc, SSLProtocolSide protocolSide, SSLConnectionType connectionType);
OSStatus SSLClose(SSLContextRef context);
OSStatus SSLSetCertificate(SSLContextRef context, CFArrayRef certRefs);
OSStatus SSLSetSessionOption(SSLContextRef context, SSLSessionOption option, bool value);
OSStatus SSLSetPeerDomainName(SSLContextRef context, const char *peerName, size_t peerNameLen);
OSStatus SSLSetIOFuncs(SSLContextRef context, SSLReadFunc readFunc, SSLWriteFunc writeFunc);
OSStatus SSLSetConnection(SSLContextRef context, SSLConnectionRef connection);
OSStatus SSLHandshake(SSLContextRef context);
OSStatus SSLCopyPeerTrust(SSLContextRef context, SecTrustRef *trust);
OSStatus SSLGetBufferedReadSize(SSLContextRef context, size_t *bufSize);
OSStatus SSLRead(SSLContextRef context, void *data, size_t dataLength, size_t *processed);
OSStatus SSLWrite(SSLContextRef context, const void *data, size_t dataLength, size_t *processed);

#endif
