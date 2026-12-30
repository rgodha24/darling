#import <Foundation/NSObject.h>

#import <Foundation/NSRunLoop.h>

NS_ASSUME_NONNULL_BEGIN


@class NSData, NSDictionary<KeyType, ObjectType>, NSError, NSStream, NSInputStream, NSOutputStream, NSRunLoop, NSString, NSURL;

typedef NSString *NSStreamPropertyKey NS_TYPED_EXTENSIBLE_ENUM;
FOUNDATION_EXPORT NSStreamPropertyKey const NSStreamSocketSecurityLevelKey;
typedef NSString *NSStreamSocketSecurityLevel NS_TYPED_ENUM;
FOUNDATION_EXPORT NSStreamSocketSecurityLevel const NSStreamSocketSecurityLevelNone;
FOUNDATION_EXPORT NSStreamSocketSecurityLevel const NSStreamSocketSecurityLevelSSLv2;
FOUNDATION_EXPORT NSStreamSocketSecurityLevel const NSStreamSocketSecurityLevelSSLv3;
FOUNDATION_EXPORT NSStreamSocketSecurityLevel const NSStreamSocketSecurityLevelTLSv1;
FOUNDATION_EXPORT NSStreamSocketSecurityLevel const NSStreamSocketSecurityLevelNegotiatedSSL;
FOUNDATION_EXPORT NSStreamPropertyKey const NSStreamSOCKSProxyConfigurationKey;
typedef NSString *NSStreamSOCKSProxyConfiguration NS_TYPED_ENUM;
FOUNDATION_EXPORT NSStreamSOCKSProxyConfiguration const NSStreamSOCKSProxyHostKey;
FOUNDATION_EXPORT NSStreamSOCKSProxyConfiguration const NSStreamSOCKSProxyPortKey;
FOUNDATION_EXPORT NSStreamSOCKSProxyConfiguration const NSStreamSOCKSProxyVersionKey;
FOUNDATION_EXPORT NSStreamSOCKSProxyConfiguration const NSStreamSOCKSProxyUserKey;
FOUNDATION_EXPORT NSStreamSOCKSProxyConfiguration const NSStreamSOCKSProxyPasswordKey;
typedef NSString *NSStreamSOCKSProxyVersion NS_TYPED_ENUM;
FOUNDATION_EXPORT NSStreamSOCKSProxyVersion const NSStreamSOCKSProxyVersion4;
FOUNDATION_EXPORT NSStreamSOCKSProxyVersion const NSStreamSOCKSProxyVersion5;
FOUNDATION_EXPORT NSStreamPropertyKey const NSStreamDataWrittenToMemoryStreamKey;
FOUNDATION_EXPORT NSStreamPropertyKey const NSStreamFileCurrentOffsetKey;
FOUNDATION_EXPORT NSString * const NSStreamSocketSSLErrorDomain;
FOUNDATION_EXPORT NSString * const NSStreamSOCKSErrorDomain;
FOUNDATION_EXPORT NSStreamPropertyKey const NSStreamNetworkServiceType;
typedef NSString *NSStreamNetworkServiceTypeValue NS_TYPED_ENUM;
FOUNDATION_EXPORT NSStreamNetworkServiceTypeValue const NSStreamNetworkServiceTypeVoIP;
FOUNDATION_EXPORT NSStreamNetworkServiceTypeValue const NSStreamNetworkServiceTypeVideo;
FOUNDATION_EXPORT NSStreamNetworkServiceTypeValue const NSStreamNetworkServiceTypeBackground;
FOUNDATION_EXPORT NSStreamNetworkServiceTypeValue const NSStreamNetworkServiceTypeVoice;
FOUNDATION_EXPORT NSStreamNetworkServiceTypeValue const NSStreamNetworkServiceTypeCallSignaling;

typedef NS_ENUM(NSUInteger, NSStreamStatus) {
    NSStreamStatusNotOpen = 0,
    NSStreamStatusOpening = 1,
    NSStreamStatusOpen    = 2,
    NSStreamStatusReading = 3,
    NSStreamStatusWriting = 4,
    NSStreamStatusAtEnd   = 5,
    NSStreamStatusClosed  = 6,
    NSStreamStatusError   = 7
};

typedef NS_OPTIONS(NSUInteger, NSStreamEvent) {
    NSStreamEventNone              = 0,
    NSStreamEventOpenCompleted     = 1UL << 0,
    NSStreamEventHasBytesAvailable = 1UL << 1,
    NSStreamEventHasSpaceAvailable = 1UL << 2,
    NSStreamEventErrorOccurred     = 1UL << 3,
    NSStreamEventEndEncountered    = 1UL << 4
};

@protocol NSStreamDelegate <NSObject>
@optional
- (void)stream:(NSStream *)aStream handleEvent:(NSStreamEvent)eventCode;
@end

@interface NSStream : NSObject

- (void)open;
- (void)close;
@property (nullable, assign) id <NSStreamDelegate> delegate;
- (nullable id)propertyForKey:(NSStreamPropertyKey)key;
- (BOOL)setProperty:(nullable id)property forKey:(NSStreamPropertyKey)key;
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)removeFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
@property (readonly) NSStreamStatus streamStatus;
@property (nullable, readonly, copy) NSError *streamError;

@end

@interface NSInputStream : NSStream

- (NSInteger)read:(uint8_t *)buffer maxLength:(NSUInteger)len;
- (BOOL)getBuffer:(uint8_t * _Nullable * _Nonnull)buffer length:(NSUInteger *)len;
@property (readonly) BOOL hasBytesAvailable;

@end

@interface NSOutputStream : NSStream

- (NSInteger)write:(const uint8_t *)buffer maxLength:(NSUInteger)len;
@property (readonly) BOOL hasSpaceAvailable;

@end

@interface NSInputStream (NSInputStreamExtensions)

+ (id)inputStreamWithData:(NSData *)data;
+ (nullable id)inputStreamWithFileAtPath:(NSString *)path;
+ (nullable id)inputStreamWithURL:(NSURL *)url;
- (id)initWithData:(NSData *)data;
- (nullable id)initWithFileAtPath:(NSString *)path;
- (nullable id)initWithURL:(NSURL *)url;

@end

@interface NSOutputStream (NSOutputStreamExtensions)

+ (id)outputStreamToMemory;
+ (id)outputStreamToBuffer:(uint8_t *)buffer capacity:(NSUInteger)capacity;
+ (id)outputStreamToFileAtPath:(NSString *)path append:(BOOL)shouldAppend;
+ (nullable id)outputStreamWithURL:(NSURL *)url append:(BOOL)shouldAppend;
- (id)initToMemory;
- (id)initToBuffer:(uint8_t *)buffer capacity:(NSUInteger)capacity;
- (nullable id)initToFileAtPath:(NSString *)path append:(BOOL)shouldAppend;
- (nullable id)initWithURL:(NSURL *)url append:(BOOL)shouldAppend;

@end

@class NSHost;
@interface NSStream (NSStreamBoundAndSocketPairs)
+ (void)getBoundStreamsWithBufferSize:(NSUInteger)bufferSize inputStream:(NSInputStream * _Nullable * _Nullable)inputStream outputStream:(NSOutputStream * _Nullable * _Nullable)outputStream;
+ (void)getStreamsToHostWithName:(NSString *)hostname port:(NSInteger)port inputStream:(NSInputStream * _Nullable * _Nullable)inputStream outputStream:(NSOutputStream * _Nullable * _Nullable)outputStream;
+ (void)getStreamsToHost:(NSHost *)host port:(NSInteger)port inputStream:(NSInputStream * _Nullable * _Nullable)inputStream outputStream:(NSOutputStream * _Nullable * _Nullable)outputStream;
@end

NS_ASSUME_NONNULL_END
