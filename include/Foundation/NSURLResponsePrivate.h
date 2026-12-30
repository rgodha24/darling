#import <Foundation/NSURLResponse.h>

NS_ASSUME_NONNULL_BEGIN


@interface NSHTTPURLResponse (Internal)

+ (BOOL)isErrorStatusCode:(NSInteger)statusCode;

@end

NS_ASSUME_NONNULL_END
