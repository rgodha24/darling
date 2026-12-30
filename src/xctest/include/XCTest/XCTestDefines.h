#ifndef XCTestDefines_h
#define XCTestDefines_h

#import <Foundation/Foundation.h>

#if defined(__cplusplus)
#define XCT_EXPORT extern "C" __attribute__((visibility("default")))
#else
#define XCT_EXPORT extern __attribute__((visibility("default")))
#endif

#define XCT_WARN_UNUSED __attribute__((warn_unused_result))
#define XCT_UNAVAILABLE(msg) __attribute__((unavailable(msg)))

XCT_EXPORT NSErrorDomain const XCTestErrorDomain;

typedef NS_ERROR_ENUM(XCTestErrorDomain, XCTestErrorCode) {
	XCTestErrorCodeTimeoutWhileWaiting,
	XCTestErrorCodeFailureWhileWaiting,
};

#endif
