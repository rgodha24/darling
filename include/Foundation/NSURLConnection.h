#import <Foundation/NSObject.h>

#import <Foundation/NSRunLoop.h>

NS_ASSUME_NONNULL_BEGIN

@class NSCachedURLResponse, NSData, NSError, NSInputStream, NSOperationQueue, NSURLRequest, NSURLResponse;

@class NSArray<ObjectType>, NSURL, NSCachedURLResponse, NSData, NSError;
@class NSURLAuthenticationChallenge, NSURLRequest, NSURLResponse;
@class NSRunLoop, NSInputStream, NSURLProtectionSpace, NSOperationQueue;

@protocol NSURLConnectionDelegate;

@class NSURLConnectionInternal;

@interface NSURLConnection : NSObject
{
    NSURLConnectionInternal *_internal;
}

+ (nullable NSURLConnection *)connectionWithRequest:(NSURLRequest *)request delegate:(nullable id<NSURLConnectionDelegate>)delegate;
+ (BOOL)canHandleRequest:(NSURLRequest *)request;
- (nullable id)initWithRequest:(NSURLRequest *)request delegate:(nullable id<NSURLConnectionDelegate>)delegate startImmediately:(BOOL)startImmediately;
- (nullable id)initWithRequest:(NSURLRequest *)request delegate:(nullable id<NSURLConnectionDelegate>)delegate;
@property (readonly, strong) NSURLRequest *originalRequest;
@property (readonly, strong) NSURLRequest *currentRequest;
- (void)start;
- (void)cancel;
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)unscheduleFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)setDelegateQueue:(nullable NSOperationQueue*)queue;

@end

@protocol NSURLConnectionDelegate <NSObject>
@optional

- (void)connection:(NSURLConnection *)connection didFailWithError:(NSError *)error;
- (BOOL)connectionShouldUseCredentialStorage:(NSURLConnection *)connection;
- (void)connection:(NSURLConnection *)connection willSendRequestForAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;

- (BOOL)connection:(NSURLConnection *)connection canAuthenticateAgainstProtectionSpace:(NSURLProtectionSpace *)protectionSpace;
- (void)connection:(NSURLConnection *)connection didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;
- (void)connection:(NSURLConnection *)connection didCancelAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge;

@end

@protocol NSURLConnectionDataDelegate <NSURLConnectionDelegate>
@optional

- (nullable NSURLRequest *)connection:(NSURLConnection *)connection willSendRequest:(NSURLRequest *)request redirectResponse:(nullable NSURLResponse *)response;
- (void)connection:(NSURLConnection *)connection didReceiveResponse:(NSURLResponse *)response;
- (void)connection:(NSURLConnection *)connection didReceiveData:(NSData *)data;
- (nullable NSInputStream *)connection:(NSURLConnection *)connection needNewBodyStream:(NSURLRequest *)request;
- (void)connection:(NSURLConnection *)connection didSendBodyData:(NSInteger)bytesWritten totalBytesWritten:(NSInteger)totalBytesWritten totalBytesExpectedToWrite:(NSInteger)totalBytesExpectedToWrite;
- (nullable NSCachedURLResponse *)connection:(NSURLConnection *)connection willCacheResponse:(NSCachedURLResponse *)cachedResponse;
- (void)connectionDidFinishLoading:(NSURLConnection *)connection;

@end

@protocol NSURLConnectionDownloadDelegate <NSURLConnectionDelegate>
@optional

- (void)connection:(NSURLConnection *)connection didWriteData:(long long)bytesWritten totalBytesWritten:(long long)totalBytesWritten expectedTotalBytes:(long long)expectedTotalBytes;
- (void)connectionDidResumeDownloading:(NSURLConnection *)connection totalBytesWritten:(long long)totalBytesWritten expectedTotalBytes:(long long) expectedTotalBytes;

@required

- (void)connectionDidFinishDownloading:(NSURLConnection *)connection destinationURL:(NSURL *) destinationURL;

@end

@interface NSURLConnection (NSURLConnectionSynchronousLoading)

+ (nullable NSData *)sendSynchronousRequest:(NSURLRequest *)request returningResponse:(NSURLResponse * _Nullable * _Nullable)response error:(NSError **)error;

@end

#if NS_BLOCKS_AVAILABLE
@interface NSURLConnection (NSURLConnectionQueuedLoading)

#if __BLOCKS__
+ (void)sendAsynchronousRequest:(NSURLRequest *)request queue:(NSOperationQueue *)queue completionHandler:(void (^)(NSURLResponse * _Nullable response, NSData * _Nullable data, NSError * _Nullable connectionError)) handler;
#endif /* __BLOCKS__ */
@end
#endif

NS_ASSUME_NONNULL_END
