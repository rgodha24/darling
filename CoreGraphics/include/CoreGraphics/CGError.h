#ifndef CGERROR_H
#define CGERROR_H

#include <stdint.h>

CF_IMPLICIT_BRIDGING_ENABLED

typedef CF_ENUM(int32_t, CGError) {
    kCGErrorSuccess = 0,
    kCGErrorFailure = 1000,
    kCGErrorIllegalArgument = 1001,
    kCGErrorInvalidConnection = 1002,
    kCGErrorInvalidContext = 1003,
    kCGErrorCannotComplete = 1004,
    kCGErrorNotImplemented = 1006,
    kCGErrorRangeCheck = 1007,
    kCGErrorTypeCheck = 1008,
    kCGErrorInvalidOperation = 1010,
    kCGErrorNoneAvailable = 1011,
};

typedef CGError CGDisplayErr;

CF_IMPLICIT_BRIDGING_DISABLED

#endif
