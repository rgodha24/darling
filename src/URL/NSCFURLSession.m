//
//  NSCFURLSession.m
//  CFNetwork
//
//  Copyright (c) 2014 Apportable. All rights reserved.
//
//  Data tasks run on libcurl (see NSURLSessionCurl.m). Redirect handling, the
//  libcurl error mapping and the response-disposition pause follow
//  swift-corelibs-foundation's URLSession (Apache License 2.0 with Runtime
//  Library Exception).
//

#import "NSCFURLSession.h"
#import "NSURLSessionCurl.h"
#import "NSURLSessionCurlErrors.h"
#import "NSURLSessionProtocol.h"
#import "NSURLProtocolInternal.h"
#import "NSURLRequestInternal.h"
#import "NSURLResponseInternal.h"
#import "CFHTTPInternal.h"
#import <CFNetwork/CFNSURLConnection.h>
#import <CFNetwork/CFURLResponse.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSURLAuthenticationChallenge.h>
#import <Foundation/NSURLCache.h>
#import <Foundation/NSURLConnection.h>
#import <Foundation/NSURLCredential.h>
#import <Foundation/NSURLCredentialStorage.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateInterval.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSHTTPCookie.h>
#import <Foundation/NSHTTPCookieStorage.h>
#import <Foundation/NSException.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSOperation.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSURLError.h>
#import <Foundation/NSURLResponse.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSStream.h>
#include <CoreFoundation/CFRunLoop.h>
#include <dispatch/dispatch.h>
#include <mach-o/dyld.h>
#include <math.h>
#include <stdlib.h>
#include <sys/utsname.h>

// swift-corelibs-foundation's limit; Apple does not document one.
static const NSUInteger kMaximumRedirects = 20;

typedef void (^DataTaskCompletionHandler)(NSData *data, NSURLResponse *response, NSError *error);

// Whether a task takes a priority it is given. A task's priority is a hint
// for the order of its transfers; the transport does not use it yet.
static BOOL acceptsTaskPriority(float priority)
{
    // QUIRK: a priority below 0 or above 1 is ignored, and the task keeps the
    // priority it had; NaN, neither, is taken. The documentation only asks for
    // a value from 0 to 1. Evidence: black-box observation on macOS 26.7.3 and
    // Mac OS X 10.14.4 (tier 2). Test: "quirk: a priority out of range is
    // ignored" in tests/nsurlsessiontask-priority.m.
    return !(priority < 0 || priority > 1);
}

@protocol _NSURLSessionMetricsDelegate
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didFinishCollectingMetrics:(NSURLSessionTaskMetrics *)metrics;
@end

// Apple sends the metrics before URLSession:task:didCompleteWithError:, whether or not the task
// has a completion handler. Delegates may wait for both before treating a task as finished.
static void deliverMetrics(__NSCFURLSession *session, NSURLSessionTask *task, NSURLSessionTaskMetrics *metrics)
{
    id delegate = [session _delegateForTask:task respondingTo:@selector(URLSession:task:didFinishCollectingMetrics:)];
    [(id <_NSURLSessionMetricsDelegate>)delegate URLSession:session task:task didFinishCollectingMetrics:metrics];
}

@interface __NSCFURLSession ()
- (NSURLSessionConfiguration *)_configurationNoCopy;
- (id)_delegateRespondingTo:(SEL)selector;
- (id)_delegateForTask:(NSURLSessionTask *)task respondingTo:(SEL)selector;
- (void)_addDelegateBlock:(void (^)(void))block;
- (void)_taskDidFinish:(NSURLSessionTask *)task;
- (id)_appleIDStatusCodes;
- (NSArray *)_registeredProtocolClasses;
@end

// Scheduling takes over the stream's delegate, and an NSInputStream subclass
// need not implement either: then the stream is only polled.
static BOOL canScheduleStream(NSInputStream *stream)
{
    SEL needed[] = { @selector(delegate), @selector(setDelegate:), @selector(scheduleInRunLoop:forMode:), @selector(removeFromRunLoop:forMode:) };
    for (size_t i = 0; i < sizeof(needed) / sizeof(needed[0]); i++)
    {
        if ([stream methodForSelector:needed[i]] == [NSInputStream instanceMethodForSelector:needed[i]])
            return NO;
    }
    id delegate = [stream delegate];
    return delegate == nil || delegate == stream;
}

// A run loop mode of the transport thread with only body streams in it.
static NSString * const kBodyStreamMode = @"org.darlinghq.NSURLSession.bodyStream";

@interface __NSCFURLSessionDataTask () <_NSURLSessionCurlTransfer, NSStreamDelegate>
- (void)_setBodyObserver:(void (^)(int64_t length, int64_t received, int64_t expected))observer;
- (void)_receivedHeaderLine:(const char *)bytes length:(size_t)length;
- (size_t)_receivedBody:(const char *)bytes length:(size_t)length;
- (void)_uploadedBytes:(int64_t)uploaded;
- (long)_readBodyStream:(char *)buffer length:(size_t)length;
- (void)_sendRequest:(NSURLRequest *)request;
- (void)_sendRequest:(NSURLRequest *)request withBodyStream:(NSInputStream *)stream;
- (void)_resumeBodyLater;
- (void)_resumeBodyOfTransfer:(void *)easy;
- (void)_redirectDecided:(NSURLRequest *)request response:(NSHTTPURLResponse *)response;
- (void)_offerChallenge:(NSArray *)spaces index:(NSUInteger)index response:(NSHTTPURLResponse *)response;
- (void)_expireChallenge:(NSUInteger)serial deadline:(CFAbsoluteTime)deadline;
- (void)_startResourceTimeout;
- (void)_openTransferWithRequest:(NSURLRequest *)request;
- (void)_startOwnTransferWithRequest:(NSURLRequest *)request;
- (void)_startHTTPTransferWithRequest:(NSURLRequest *)request;
- (void)_offerRequest:(NSURLRequest *)request toProtocolClasses:(NSArray *)classes;
- (NSArray *)_protocolClasses;
- (void)_detachProtocol;
- (void)_deliverProtocolEvents;
- (void)_expireProtocolLoad:(NSUInteger)serial;
- (void)_followRedirect;
- (void)_askAppleIDContext:(NSHTTPURLResponse *)response answer:(_NSURLSessionAppleIDAnswer)answer;
- (void)_askAppleIDContextAboutResponse;
@end

// Whether a comma-separated header field (Cache-Control, Vary, ...) has the token, with or without a value.
static BOOL fieldHasToken(NSString *field, NSString *token)
{
    for (NSString *part in [field componentsSeparatedByString:@","])
    {
        NSString *name = [[part componentsSeparatedByString:@"="] objectAtIndex:0];
        if ([[name stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] caseInsensitiveCompare:token] == NSOrderedSame)
            return YES;
    }
    return NO;
}

// Resume data is Darling's own property list; what is in it is private on macOS too. The bytes received so far are
// part of it, so there is no temporary file that could be gone when the download goes on, or stay when it never does.
static NSString * const kResumeRequest = @"org.darlinghq.resume.request";
static NSString * const kResumeValidator = @"org.darlinghq.resume.validator";
static NSString * const kResumeBody = @"org.darlinghq.resume.body";

static NSDictionary *readResumeData(NSData *data, NSURLRequest **request)
{
    NSDictionary *state = data != nil ? [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL] : nil;
    if (![state isKindOfClass:[NSDictionary class]] || ![[state objectForKey:kResumeRequest] isKindOfClass:[NSData class]] ||
        ![[state objectForKey:kResumeValidator] isKindOfClass:[NSString class]] || ![[state objectForKey:kResumeBody] isKindOfClass:[NSData class]])
        return nil;
    *request = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSURLRequest class] fromData:[state objectForKey:kResumeRequest] error:NULL];
    return *request != nil ? state : nil;
}

static NSError *errorWithResumeData(NSError *error, NSData *data)
{
    if (data == nil)
        return error;
    NSMutableDictionary *info = [NSMutableDictionary dictionaryWithDictionary:[error userInfo]];
    [info setObject:data forKey:NSURLSessionDownloadTaskResumeData];
    return [NSError errorWithDomain:[error domain] code:[error code] userInfo:info];
}

@implementation __NSCFURLSession

@synthesize delegateQueue = _delegateQueue;

- (id)initWithConfiguration:(NSURLSessionConfiguration *)configuration delegate:(id <NSURLSessionDelegate>)delegate delegateQueue:(NSOperationQueue *)queue
{
    if (configuration == nil)
    {
        [self release];
        [NSException raise:NSInvalidArgumentException format:@"NSURLSession requires a configuration"];
    }
    self = [super init];
    if (self)
    {
        _configuration = [configuration copy];
        _delegate = [delegate retain];
        if (queue != nil)
        {
            _delegateQueue = [queue retain];
        }
        else
        {
            _delegateQueue = [[NSOperationQueue alloc] init];
            [_delegateQueue setMaxConcurrentOperationCount:1];
        }
        _lock = [[NSLock alloc] init];
        _tasks = [[NSMutableSet alloc] init];
        _nextTaskIdentifier = 1;
        _appleIDStatusCodes = [[[_configuration _appleIDContext] relevantHTTPStatusCodes] copy];
    }
    return self;
}

- (void)dealloc
{
    [_configuration release];
    [_delegateQueue release];
    [_delegate release];
    [_sessionDescription release];
    [_lock release];
    [_tasks release];
    [_appleIDStatusCodes release];
    [super dealloc];
}

- (id)_appleIDStatusCodes
{
    return _appleIDStatusCodes;
}

- (void)_markShared
{
    _isSharedSession = YES;
}

// +[NSURLProtocol registerClass:] is for the shared session; the others have their configuration's classes.
- (NSArray *)_registeredProtocolClasses
{
    return _isSharedSession ? [NSURLProtocol _registeredClasses] : [NSArray array];
}

- (NSURLSessionConfiguration *)configuration
{
    return [[_configuration copy] autorelease];
}

- (NSURLSessionConfiguration *)_configurationNoCopy
{
    return _configuration;
}

- (id <NSURLSessionDelegate>)delegate
{
    [_lock lock];
    id delegate = [_delegate retain];
    [_lock unlock];
    return [delegate autorelease];
}

- (id)_delegateRespondingTo:(SEL)selector
{
    id delegate = [self delegate];
    return [delegate respondsToSelector:selector] ? delegate : nil;
}

// A message about a task goes to the task's own delegate when it implements
// it, and otherwise to the session's.
- (id)_delegateForTask:(NSURLSessionTask *)task respondingTo:(SEL)selector
{
    id delegate = [task delegate];
    if ([delegate respondsToSelector:selector])
        return delegate;
    return [self _delegateRespondingTo:selector];
}

- (NSString *)sessionDescription
{
    [_lock lock];
    NSString *description = [_sessionDescription retain];
    [_lock unlock];
    return [description autorelease];
}

- (void)setSessionDescription:(NSString *)description
{
    NSString *copy = [description copy];
    [_lock lock];
    NSString *old = _sessionDescription;
    _sessionDescription = copy;
    [_lock unlock];
    [old release];
}

- (void)_addDelegateBlock:(void (^)(void))block
{
    [_delegateQueue addOperationWithBlock:block];
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request completionHandler:(DataTaskCompletionHandler)completionHandler
{
    if (request == nil)
    {
        [NSException raise:NSInvalidArgumentException format:@"Cannot create a data task without a request"];
    }
    [_lock lock];
    if (_invalid)
    {
        [_lock unlock];
        [NSException raise:NSGenericException format:@"Task created in a session that has been invalidated"];
    }
    __NSCFURLSessionDataTask *task = [[__NSCFURLSessionDataTask alloc] _initWithSession:self request:request identifier:_nextTaskIdentifier++ completionHandler:completionHandler];
    [_tasks addObject:task];
    [_lock unlock];
    return [task autorelease];
}

- (NSURLSessionDataTask *)dataTaskWithRequest:(NSURLRequest *)request
{
    return [self dataTaskWithRequest:request completionHandler:nil];
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url completionHandler:(DataTaskCompletionHandler)completionHandler
{
    return [self dataTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

- (NSURLSessionDataTask *)dataTaskWithURL:(NSURL *)url
{
    return [self dataTaskWithURL:url completionHandler:nil];
}

- (NSURLSessionDataTask *)dataTaskWithHTTPGetRequest:(NSURL *)url
{
    return [self dataTaskWithURL:url completionHandler:nil];
}

- (NSURLSessionDataTask *)dataTaskWithHTTPGetRequest:(NSURL *)url completionHandler:(DataTaskCompletionHandler)completionHandler
{
    return [self dataTaskWithURL:url completionHandler:completionHandler];
}

- (NSURLSessionDownloadTask *)_downloadTaskWithRequest:(NSURLRequest *)request resumeState:(NSDictionary *)state data:(NSData *)resumeData completionHandler:(DownloadTaskCompletionHandler)completionHandler
{
    if (request == nil)
    {
        [NSException raise:NSInvalidArgumentException format:@"Cannot create a download task without a request"];
    }
    [_lock lock];
    if (_invalid)
    {
        [_lock unlock];
        [NSException raise:NSGenericException format:@"Task created in a session that has been invalidated"];
    }
    __NSCFURLSessionDownloadTask *task = [[__NSCFURLSessionDownloadTask alloc] _initWithSession:self request:request identifier:_nextTaskIdentifier++ completionHandler:completionHandler];
    [task _setResumeState:state data:resumeData];
    [_tasks addObject:task];
    [_lock unlock];
    return [task autorelease];
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request completionHandler:(DownloadTaskCompletionHandler)completionHandler
{
    return [self _downloadTaskWithRequest:request resumeState:nil data:nil completionHandler:completionHandler];
}

- (NSURLSessionDownloadTask *)downloadTaskWithRequest:(NSURLRequest *)request
{
    return [self downloadTaskWithRequest:request completionHandler:nil];
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url completionHandler:(DownloadTaskCompletionHandler)completionHandler
{
    return [self downloadTaskWithRequest:[NSURLRequest requestWithURL:url] completionHandler:completionHandler];
}

- (NSURLSessionDownloadTask *)downloadTaskWithURL:(NSURL *)url
{
    return [self downloadTaskWithURL:url completionHandler:nil];
}

- (NSURLSessionDownloadTask *)downloadTaskWithResumeData:(NSData *)resumeData completionHandler:(DownloadTaskCompletionHandler)completionHandler
{
    NSURLRequest *request = nil;
    NSDictionary *state = readResumeData(resumeData, &request);
    // Data that is not resume data makes a task that fails.
    if (state == nil)
        request = [NSURLRequest requestWithURL:[NSURL URLWithString:@"about:blank"]];
    return [self _downloadTaskWithRequest:request resumeState:state data:resumeData completionHandler:completionHandler];
}

- (NSURLSessionDownloadTask *)downloadTaskWithResumeData:(NSData *)resumeData
{
    return [self downloadTaskWithResumeData:resumeData completionHandler:nil];
}

// Documented: the body data and body stream of the request are ignored.
- (NSURLSessionUploadTask *)_uploadTaskWithRequest:(NSURLRequest *)request body:(NSData *)body error:(NSError *)error completionHandler:(DataTaskCompletionHandler)completionHandler
{
    NSURLSessionDataTask *task = [self dataTaskWithRequest:request completionHandler:completionHandler];
    [(__NSCFURLSessionDataTask *)task _setTaskBody:body error:error];
    return (NSURLSessionUploadTask *)task;
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL completionHandler:(DataTaskCompletionHandler)completionHandler
{
    NSError *error = nil;
    // Read, not mapped: a mapped file that shrinks before it is sent kills the
    // process.
    NSData *body = [NSData dataWithContentsOfURL:fileURL options:0 error:&error];
    return [self _uploadTaskWithRequest:request body:body error:body != nil ? nil : error completionHandler:completionHandler];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromFile:(NSURL *)fileURL
{
    return [self uploadTaskWithRequest:request fromFile:fileURL completionHandler:nil];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData completionHandler:(DataTaskCompletionHandler)completionHandler
{
    return [self _uploadTaskWithRequest:request body:bodyData != nil ? bodyData : [NSData data] error:nil completionHandler:completionHandler];
}

- (NSURLSessionUploadTask *)uploadTaskWithRequest:(NSURLRequest *)request fromData:(NSData *)bodyData
{
    return [self uploadTaskWithRequest:request fromData:bodyData completionHandler:nil];
}

- (NSURLSessionUploadTask *)uploadTaskWithStreamedRequest:(NSURLRequest *)request
{
    NSURLSessionDataTask *task = [self dataTaskWithRequest:request completionHandler:nil];
    [(__NSCFURLSessionDataTask *)task _setStreamedUploadTask];
    return (NSURLSessionUploadTask *)task;
}

// The tasks of the session that have not completed.
- (NSArray *)_unfinishedTasks
{
    NSMutableArray *unfinished = [NSMutableArray array];
    [_lock lock];
    for (NSURLSessionTask *task in _tasks)
    {
        if ([task state] != NSURLSessionTaskStateCompleted)
            [unfinished addObject:task];
    }
    [_lock unlock];
    return unfinished;
}

- (void)getTasksWithCompletionHandler:(void (^)(NSArray *dataTasks, NSArray *uploadTasks, NSArray *downloadTasks))completionHandler
{
    NSMutableArray *dataTasks = [NSMutableArray array], *uploadTasks = [NSMutableArray array], *downloadTasks = [NSMutableArray array];
    for (NSURLSessionTask *task in [self _unfinishedTasks])
    {
        if ([task isKindOfClass:[NSURLSessionUploadTask class]])
            [uploadTasks addObject:task];
        else if ([task isKindOfClass:[NSURLSessionDataTask class]])
            [dataTasks addObject:task];
        else if ([task isKindOfClass:[NSURLSessionDownloadTask class]])
            [downloadTasks addObject:task];
    }
    [self _addDelegateBlock:^{
        completionHandler(dataTasks, uploadTasks, downloadTasks);
    }];
}

// Documented (macOS 10.11): the handler gets every task of the session. As on macOS (observed on 26.7.3), it runs on the
// delegate queue.
- (void)getAllTasksWithCompletionHandler:(void (^)(NSArray *tasks))completionHandler
{
    NSArray *tasks = [self _unfinishedTasks];
    [self _addDelegateBlock:^{
        completionHandler(tasks);
    }];
}

// Runs the completion handler of flush and reset. Observed on macOS 26.7.3 and 10.14.4 (black-box probe,
// tests/nsurlsession-reset-flush.m): the handler is called asynchronously on a queue of the session's own, not on
// the delegate queue, and a nil handler is accepted.
static void deliverFlushCompletion(void (^completionHandler)(void))
{
    if (completionHandler == nil)
        return;
    static __CFOnceToken once;
    static dispatch_queue_t queue;
    CF_ONCE_BEGIN(once)
        queue = dispatch_queue_create("org.darlinghq.NSURLSession.work", DISPATCH_QUEUE_SERIAL);
    CF_ONCE_END(once);
    dispatch_async(queue, completionHandler);
}

// Observed on macOS 26.7.3 and 10.14.4: a request sent after a flush or a reset keeps using the session's idle
// connection (the documentation says later requests use a new one, but the observation is what applications see).
// The cookie store already writes through to disk on every change, the credential store has no disk file, and the
// cache has no separate transient part, so there is nothing else to flush.
- (void)flushWithCompletionHandler:(void (^)(void))completionHandler
{
    deliverFlushCompletion(completionHandler);
}

// Documented: empties all cookies, caches and credential stores and flushes. Only the stores of this session's
// configuration are emptied. Downloads are written to disk as they arrive, so there is nothing to flush for them.
- (void)resetWithCompletionHandler:(void (^)(void))completionHandler
{
    NSHTTPCookieStorage *cookies = [_configuration HTTPCookieStorage];
    [cookies removeCookiesSinceDate:[NSDate distantPast]];

    NSURLCredentialStorage *credentials = [_configuration URLCredentialStorage];
    NSDictionary *all = [credentials allCredentials];
    for (NSURLProtectionSpace *space in all)
    {
        for (NSURLCredential *credential in [[all objectForKey:space] allValues])
            [credentials removeCredential:credential forProtectionSpace:space];
    }

    [[_configuration URLCache] removeAllCachedResponses];
    [self flushWithCompletionHandler:completionHandler];
}

// Returns YES if the caller must deliver the invalidation.
- (BOOL)_invalidateLocked
{
    if (_invalid)
        return NO;
    _invalid = YES;
    return [_tasks count] == 0;
}

- (void)_deliverInvalidation
{
    [self _addDelegateBlock:^{
        id delegate = [self _delegateRespondingTo:@selector(URLSession:didBecomeInvalidWithError:)];
        [delegate URLSession:self didBecomeInvalidWithError:nil];
        [_lock lock];
        id old = _delegate;
        _delegate = nil;
        [_lock unlock];
        [old release];
    }];
}

- (void)finishTasksAndInvalidate
{
    if (_isSharedSession)
        return;
    [_lock lock];
    BOOL deliver = [self _invalidateLocked];
    [_lock unlock];
    if (deliver)
        [self _deliverInvalidation];
}

- (void)invalidateAndCancel
{
    if (_isSharedSession)
        return;
    [_lock lock];
    BOOL deliver = [self _invalidateLocked];
    NSArray *tasks = [_tasks allObjects];
    [_lock unlock];
    for (NSURLSessionTask *task in tasks)
        [task cancel];
    if (deliver)
        [self _deliverInvalidation];
}

// Called on the delegate queue after the task's last callback.
- (void)_taskDidFinish:(NSURLSessionTask *)task
{
    [_lock lock];
    // The data task inside a download task is not one of the session's.
    BOOL deliver = _invalid && [_tasks containsObject:task] && [_tasks count] == 1;
    [_tasks removeObject:task];
    [_lock unlock];
    if (deliver)
        [self _deliverInvalidation];
}

@end

NSString *_NSURLSessionDefaultUserAgent(void)
{
    return (NSString *)_CFNetworkUserAgentString();
}

static size_t headerCallback(char *buffer, size_t size, size_t count, void *task)
{
    [(__NSCFURLSessionDataTask *)task _receivedHeaderLine:buffer length:size * count];
    return size * count;
}

static size_t writeCallback(char *buffer, size_t size, size_t count, void *task)
{
    return [(__NSCFURLSessionDataTask *)task _receivedBody:buffer length:size * count];
}

static int progressCallback(void *task, curl_off_t downloadTotal, curl_off_t downloaded, curl_off_t uploadTotal, curl_off_t uploaded)
{
    [(__NSCFURLSessionDataTask *)task _uploadedBytes:uploaded];
    return 0;
}

static long readBodyStream(void *task, char *buffer, size_t length)
{
    return [(__NSCFURLSessionDataTask *)task _readBodyStream:buffer length:length];
}

NSHTTPCookieStorage *_NSURLSessionCookieStorageForRequest(NSURLSessionConfiguration *configuration, NSURLRequest *request)
{
    if (![configuration HTTPShouldSetCookies] || ![request HTTPShouldHandleCookies])
        return nil;
    return [configuration HTTPCookieStorage];
}

BOOL _NSURLSessionHasCookieHeader(NSURLSessionConfiguration *configuration, NSURLRequest *request)
{
    NSDictionary *sources[2] = { [request allHTTPHeaderFields], [configuration HTTPAdditionalHeaders] };
    for (int i = 0; i < 2; i++)
    {
        for (NSString *name in sources[i])
        {
            if ([name caseInsensitiveCompare:@"Cookie"] == NSOrderedSame)
                return YES;
        }
    }
    return NO;
}

// The storage's -getCookiesForTask:completionHandler: may answer later and on any thread.
void _NSURLSessionGetCookieHeader(NSHTTPCookieStorage *storage, NSURLSessionTask *task, void (^block)(NSString *header))
{
    void (^copy)(NSString *) = [block copy];
    [storage getCookiesForTask:task completionHandler:^(NSArray *cookies) {
        NSString *header = [[[NSHTTPCookie requestHeaderFieldsWithCookies:cookies ? cookies : @[]] objectForKey:@"Cookie"] copy];
        _NSURLSessionCurlPerform(^{
            copy(header);
            [copy release];
            [header release];
        });
    }];
}

void _NSURLSessionStoreResponseCookies(NSHTTPCookieStorage *storage, NSURLSessionTask *task, NSHTTPURLResponse *response)
{
    if (storage == nil)
        return;
    NSArray *cookies = [NSHTTPCookie cookiesWithResponseHeaderFields:[response allHeaderFields] forURL:[[task currentRequest] URL]];
    if ([cookies count] != 0)
        [storage storeCookies:cookies forTask:task];
}

static BOOL isRedirectStatus(NSInteger status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

// CR or LF would let a field add header lines or split the request.
static BOOL isValidHeaderField(NSString *name, NSString *value)
{
    static NSCharacterSet *badNameCharacters, *badValueCharacters;
    static __CFOnceToken once;
    CF_ONCE_BEGIN(once)
        badNameCharacters = [[NSCharacterSet characterSetWithCharactersInString:@"\r\n: \t"] retain];
        badValueCharacters = [[NSCharacterSet characterSetWithCharactersInString:@"\r\n"] retain];
    CF_ONCE_END(once);
    return [name length] != 0 &&
        [name rangeOfCharacterFromSet:badNameCharacters].location == NSNotFound &&
        [value rangeOfCharacterFromSet:badValueCharacters].location == NSNotFound;
}

static NSInteger effectivePort(NSURL *url)
{
    if ([url port] != nil)
        return [[url port] integerValue];
    return [[[url scheme] lowercaseString] isEqualToString:@"https"] ? 443 : 80;
}

static _NSURLSessionAuthOrigin originOfURL(NSURL *url)
{
    return (_NSURLSessionAuthOrigin){ [[url scheme] UTF8String], [[url host] UTF8String], effectivePort(url) };
}

// The bytes of the field, which the header lines were read from as Latin-1.
static const char *challengeField(NSHTTPURLResponse *response)
{
    return [[response valueForHTTPHeaderField:@"WWW-Authenticate"] cStringUsingEncoding:NSISOLatin1StringEncoding];
}

static BOOL isSameOrigin(NSURL *a, NSURL *b)
{
    if ([a host] == nil || [b host] == nil)
        return NO;
    return [[a scheme] caseInsensitiveCompare:[b scheme]] == NSOrderedSame &&
        [[a host] caseInsensitiveCompare:[b host]] == NSOrderedSame &&
        effectivePort(a) == effectivePort(b);
}

@implementation __NSCFURLSessionDataTask

- (id)_initWithSession:(__NSCFURLSession *)session request:(NSURLRequest *)request identifier:(NSUInteger)identifier completionHandler:(DataTaskCompletionHandler)completionHandler
{
    self = [super init];
    if (self)
    {
        _session = [session retain];
        _taskIdentifier = identifier;
        _originalRequest = [request copy];
        _currentRequest = [_originalRequest retain];
        _completionHandler = [completionHandler copy];
        _state = NSURLSessionTaskStateSuspended;
        _suspendCount = 1;
        _priority = NSURLSessionTaskPriorityDefault;
        _countOfBytesExpectedToSend = [[request HTTPBody] length];
        _pendingHeaderLines = [[NSMutableArray alloc] init];
        _settings = [[_NSURLSessionTaskSettings alloc] init];
        if ([_session _appleIDStatusCodes] != nil)
            _appleIDContext = [[[_session _configurationNoCopy] _appleIDContext] copy];
    }
    return self;
}

- (_NSURLSessionTaskSettings *)_settings
{
    return _settings;
}

// The session's configuration, or the one adopted for this task alone.
- (NSURLSessionConfiguration *)_configuration
{
    NSURLSessionConfiguration *configuration = [_settings effectiveConfiguration];
    return configuration != nil ? configuration : [_session _configurationNoCopy];
}

- (void)dealloc
{
    [_session release];
    [_originalRequest release];
    [_currentRequest release];
    [_response release];
    [_taskDescription release];
    [_error release];
    [_completionHandler release];
    [_pendingHTTPVersion release];
    [_pendingHeaderLines release];
    [_receivedData release];
    [_bodyObserver release];
    [_redirectBody release];
    [_redirectRequest release];
    [_redirectResponse release];
    [_credential release];
    [_credentialURL release];
    [_appleIDContext release];
    [_appleIDHeaders release];
    [_taskBody release];
    [_taskBodyError release];
    [_bodyStream release];
    [_sentBodyStreams release];
    [_delegate release];
    [_settings release];
    [_protocolRequest release];
    [_protocolEvents release];
    [_staleResponse release];
    [_notModifiedResponse release];
    [_cacheBody release];
    [_resumeState release];
    [_resumeData release];
    free(_curlErrorBuffer);
    [super dealloc];
}

// An upload task is a data task here with another body; NSURLSessionUploadTask adds nothing to its superclass.
- (BOOL)isKindOfClass:(Class)class
{
    return (_isUploadTask && class == [NSURLSessionUploadTask class]) || [super isKindOfClass:class];
}

- (NSUInteger)taskIdentifier
{
    return _taskIdentifier;
}

- (NSURLRequest *)originalRequest
{
    return _originalRequest;
}

#define LOCKED_GETTER(type, name, ivar) \
- (type)name \
{ \
    @synchronized(self) { return ivar; } \
}

#define LOCKED_OBJECT_GETTER(type, name, ivar) \
- (type)name \
{ \
    @synchronized(self) { return [[ivar retain] autorelease]; } \
}

LOCKED_OBJECT_GETTER(NSURLRequest *, currentRequest, _currentRequest)
LOCKED_OBJECT_GETTER(NSURLResponse *, response, _response)
LOCKED_OBJECT_GETTER(NSError *, error, _error)
LOCKED_OBJECT_GETTER(NSString *, taskDescription, _taskDescription)
LOCKED_GETTER(NSURLSessionTaskState, state, _state)
LOCKED_GETTER(int64_t, countOfBytesReceived, _countOfBytesReceived)
LOCKED_GETTER(int64_t, countOfBytesSent, _countOfBytesSent)
LOCKED_GETTER(int64_t, countOfBytesExpectedToSend, _countOfBytesExpectedToSend)
LOCKED_GETTER(int64_t, countOfBytesExpectedToReceive, _countOfBytesExpectedToReceive)

- (void)setTaskDescription:(NSString *)taskDescription
{
    NSString *copy = [taskDescription copy];
    @synchronized(self)
    {
        [_taskDescription release];
        _taskDescription = copy;
    }
}

LOCKED_GETTER(float, priority, _priority)

- (void)setPriority:(float)priority
{
    if (!acceptsTaskPriority(priority))
        return;
    @synchronized(self)
    {
        _priority = priority;
    }
}

LOCKED_OBJECT_GETTER(id <NSURLSessionTaskDelegate>, delegate, _delegate)

- (void)setDelegate:(id <NSURLSessionTaskDelegate>)delegate
{
    id old;
    [delegate retain];
    @synchronized(self)
    {
        old = _delegate;
        _delegate = delegate;
    }
    [old release];
}

- (NSError *)_errorWithCode:(NSInteger)code description:(NSString *)description
{
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    if (description != nil)
        [info setObject:description forKey:NSLocalizedDescriptionKey];
    NSURL *url = [[self currentRequest] URL];
    if (url != nil)
    {
        [info setObject:url forKey:NSURLErrorFailingURLErrorKey];
        [info setObject:[url absoluteString] forKey:NSURLErrorFailingURLStringErrorKey];
    }
    return [NSError errorWithDomain:NSURLErrorDomain code:code userInfo:info];
}

- (void)resume
{
    BOOL start;
    @synchronized(self)
    {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling || _suspendCount == 0)
            return;
        if (--_suspendCount > 0)
            return;
        _state = NSURLSessionTaskStateRunning;
        start = !_started;
        _started = YES;
        if (start)
            _startTime = CFAbsoluteTimeGetCurrent();
    }

    NSString *loadError = nil;
    if (_NSURLSessionCurlGetAPI(&loadError) == NULL)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorUnknown description:loadError]];
        return;
    }
    _NSURLSessionCurlPerform(^{
        if (start)
            [self _startTransferWithRequest:_currentRequest];
        else
            [self _updatePause];
    });
}

- (void)suspend
{
    BOOL started;
    @synchronized(self)
    {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling)
            return;
        if (++_suspendCount > 1)
            return;
        _state = NSURLSessionTaskStateSuspended;
        started = _started;
    }
    if (started)
    {
        _NSURLSessionCurlPerform(^{
            [self _updatePause];
        });
    }
}

- (void)cancel
{
    BOOL started;
    @synchronized(self)
    {
        if (_state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling)
            return;
        _state = NSURLSessionTaskStateCanceling;
        started = _started;
    }
    NSError *error = [self _errorWithCode:NSURLErrorCancelled description:@"cancelled"];
    if (started)
    {
        _NSURLSessionCurlPerform(^{
            [self _abortTransfer];
            [self _finishWithError:error];
        });
    }
    else
    {
        [self _finishWithError:error];
    }
}

- (void)_setResumeState:(NSDictionary *)state data:(NSData *)data
{
    _resumeState = [state retain];
    _resumeData = [data copy];
}

- (void)_cancelProducingResumeData:(void (^)(NSData *resumeData))handler
{
    BOOL started, over;
    @synchronized(self)
    {
        over = _state == NSURLSessionTaskStateCompleted || _state == NSURLSessionTaskStateCanceling;
        if (!over)
            _state = NSURLSessionTaskStateCanceling;
        started = _started;
    }
    void (^finish)(void) = ^{
        NSData *data = over || _finished ? nil : [self _makeResumeData];
        [_session _addDelegateBlock:^{
            handler(data);
        }];
        if (over)
            return;
        [self _abortTransfer];
        [self _finishWithError:errorWithResumeData([self _errorWithCode:NSURLErrorCancelled description:@"cancelled"], data)];
    };
    if (started)
        _NSURLSessionCurlPerform(finish);
    else
        finish();
}

// The methods below run on the transport thread unless noted.

// Documented conditions of -[NSURLSessionDownloadTask cancelByProducingResumeData:]: an HTTP or HTTPS GET request, an
// ETag or Last-Modified field in the response, and a server that supports byte ranges.
- (NSData *)_makeResumeData
{
    if (_downloadTask == nil || _protocol != nil || [_originalRequest HTTPBody] != nil || [_originalRequest HTTPBodyStream] != nil ||
        [[_originalRequest HTTPMethod] caseInsensitiveCompare:@"GET"] != NSOrderedSame)
        return nil;
    NSHTTPURLResponse *response = (NSHTTPURLResponse *)[self response];
    if (response == nil)
        return _resumeData;
    if (![response isKindOfClass:[NSHTTPURLResponse class]] || [_receivedData length] == 0 || [response valueForHTTPHeaderField:@"Content-Encoding"] != nil ||
        !([response statusCode] == 206 || ([response statusCode] == 200 && fieldHasToken([response valueForHTTPHeaderField:@"Accept-Ranges"], @"bytes"))))
        return nil;
    // If-Range takes no weak entity tag (RFC 9110 13.1.5).
    NSString *validator = [response valueForHTTPHeaderField:@"ETag"];
    if (validator == nil || [validator hasPrefix:@"W/"])
        validator = [response valueForHTTPHeaderField:@"Last-Modified"];
    if (validator == nil && [response statusCode] == 206)
        validator = [_resumeState objectForKey:kResumeValidator];
    if (validator == nil)
        return nil;
    NSData *body = [[_receivedData copy] autorelease];
    // A range past the last byte cannot be asked for.
    if (_countOfBytesExpectedToReceive >= 0 && (int64_t)[body length] >= _countOfBytesExpectedToReceive)
        body = [body subdataWithRange:NSMakeRange(0, [body length] - 1)];
    NSData *request = [NSKeyedArchiver archivedDataWithRootObject:_originalRequest requiringSecureCoding:YES error:NULL];
    if (request == nil || [body length] == 0)
        return nil;
    return [NSPropertyListSerialization dataWithPropertyList:[NSDictionary dictionaryWithObjectsAndKeys:request, kResumeRequest,
        validator, kResumeValidator, body, kResumeBody, nil] format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
}

// The server sends the rest of the download, or all of it if it has changed. NO if it sent another part.
- (BOOL)_resumeWithResponse:(NSHTTPURLResponse *)response
{
    NSData *body = [_resumeState objectForKey:kResumeBody];
    if ([response statusCode] == 206)
    {
        NSString *range = [response valueForHTTPHeaderField:@"Content-Range"];
        if (![[range lowercaseString] hasPrefix:[NSString stringWithFormat:@"bytes %lu-", (unsigned long)[body length]]])
            return NO;
        [_receivedData release];
        _receivedData = [body mutableCopy];
        _resumeOffset = [body length];
    }
    int64_t offset = _resumeOffset;
    int64_t expected = [response expectedContentLength];
    NSURLSessionDownloadTask *task = (NSURLSessionDownloadTask *)_downloadTask;
    id delegate = [_session _delegateForTask:task respondingTo:@selector(URLSession:downloadTask:didResumeAtOffset:expectedTotalBytes:)];
    if (delegate != nil)
    {
        [_session _addDelegateBlock:^{
            [delegate URLSession:_session downloadTask:task didResumeAtOffset:offset
                expectedTotalBytes:expected >= 0 ? offset + expected : NSURLSessionTransferSizeUnknown];
        }];
    }
    return YES;
}

// The session's cache, for a request whose response may be in it. A download goes to a file and not to the cache, and a
// request with conditions or a range of its own asks for something that a stored response is not.
- (NSURLCache *)_cacheForRequest:(NSURLRequest *)request
{
    if (_downloadTask != nil || _isUploadTask || _appleIDContext != nil || [_settings preconnect] || [request HTTPBody] != nil ||
        [request HTTPBodyStream] != nil || [[request HTTPMethod] caseInsensitiveCompare:@"GET"] != NSOrderedSame)
        return nil;
    for (NSString *name in @[ @"Range", @"If-Range", @"If-Match", @"If-None-Match", @"If-Modified-Since", @"If-Unmodified-Since" ])
    {
        if ([request valueForHTTPHeaderField:name] != nil)
            return nil;
    }
    return [[self _configuration] URLCache];
}

- (NSURLRequestCachePolicy)_cachePolicyForRequest:(NSURLRequest *)request
{
    NSURLRequestCachePolicy policy = [request cachePolicy];
    return policy != NSURLRequestUseProtocolCachePolicy ? policy : [[self _configuration] requestCachePolicy];
}

- (void)_startCachedTransferWithRequest:(NSURLRequest *)request
{
    NSURLRequestCachePolicy policy = [self _cachePolicyForRequest:request];
    NSURLCache *cache = [self _cacheForRequest:request];
    if (cache == nil || policy == NSURLRequestReloadIgnoringLocalCacheData || policy == NSURLRequestReloadIgnoringLocalAndRemoteCacheData)
    {
        [self _useCachedResponse:nil policy:policy request:request];
        return;
    }
    // Read and set on the transport thread. A subclass of NSURLCache may answer on any thread.
    __block BOOL answered = NO;
    [cache getCachedResponseForDataTask:self completionHandler:^(NSCachedURLResponse *found) {
        [found retain];
        _NSURLSessionCurlPerform(^{
            if (!answered && !_finished)
            {
                answered = YES;
                [self _useCachedResponse:found policy:policy request:request];
            }
            [found release];
        });
    }];
}

- (void)_useCachedResponse:(NSCachedURLResponse *)found policy:(NSURLRequestCachePolicy)policy request:(NSURLRequest *)request
{
    NSHTTPURLResponse *response = (NSHTTPURLResponse *)[found response];
    BOOL anyAge = policy == NSURLRequestReturnCacheDataElseLoad || policy == NSURLRequestReturnCacheDataDontLoad;
    BOOL fits = [response isKindOfClass:[NSHTTPURLResponse class]];
    // The request that a stored response was for is not kept, so one that depends on its fields is only used when any will do.
    for (NSString *name in [[response valueForHTTPHeaderField:@"Vary"] componentsSeparatedByString:@","])
        fits = fits && [[name stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] caseInsensitiveCompare:@"Accept-Encoding"] == NSOrderedSame;

    if (found != nil && (anyAge || (fits && policy != NSURLRequestReloadRevalidatingCacheData &&
            _CFURLResponseChooseSourceWithRequest([response _CFURLResponse], [request _CFURLRequest], CFAbsoluteTimeGetCurrent()) == kCFURLResponseSourceCache)))
    {
        [self _localTransferDidLoad:[found data] response:response error:nil];
        return;
    }
    if (policy == NSURLRequestReturnCacheDataDontLoad)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorResourceUnavailable description:@"resource unavailable"]];
        return;
    }
    if (fits && ([response valueForHTTPHeaderField:@"ETag"] != nil || [response valueForHTTPHeaderField:@"Last-Modified"] != nil))
        _staleResponse = [found retain];
    [self _startHTTPTransferWithRequest:request];
}

// Documented conditions of URLSession:dataTask:willCacheResponse:completionHandler:. Without a disk cache the size that
// a response may have is a share of the memory cache.
- (void)_startCachingResponse:(NSHTTPURLResponse *)response
{
    NSURLCache *cache = [self _cacheForRequest:_currentRequest];
    NSInteger status = [response statusCode];
    NSString *control = [response valueForHTTPHeaderField:@"Cache-Control"];
    if (cache == nil || status < 200 || status > 299 || status == 206 || fieldHasToken(control, @"no-store") ||
        fieldHasToken([_currentRequest valueForHTTPHeaderField:@"Cache-Control"], @"no-store") || fieldHasToken([response valueForHTTPHeaderField:@"Vary"], @"*"))
        return;
    // A response to a request with credentials may be another user's next time (RFC 9111 3.5).
    if ((_sentCredential || [_currentRequest valueForHTTPHeaderField:@"Authorization"] != nil) && !fieldHasToken(control, @"public") &&
        !fieldHasToken(control, @"must-revalidate") && !fieldHasToken(control, @"s-maxage"))
        return;
    _cacheBodyLimit = ([cache diskCapacity] != 0 ? [cache diskCapacity] : [cache memoryCapacity]) / 20;
    if ([response expectedContentLength] <= (int64_t)_cacheBodyLimit)
        _cacheBody = [[NSMutableData alloc] init];
}

- (void)_storeResponse
{
    NSURLCache *cache = [[self _configuration] URLCache];
    NSCachedURLResponse *proposed = [[[NSCachedURLResponse alloc] initWithResponse:[self response] data:_cacheBody] autorelease];
    id delegate = _completionHandler == nil ? [_session _delegateForTask:self respondingTo:@selector(URLSession:dataTask:willCacheResponse:completionHandler:)] : nil;
    [_session _addDelegateBlock:^{
        void (^store)(NSCachedURLResponse *) = ^(NSCachedURLResponse *chosen) {
            if (chosen != nil && [chosen storagePolicy] != NSURLCacheStorageNotAllowed)
                [cache storeCachedResponse:chosen forDataTask:self];
        };
        if (delegate != nil)
            [delegate URLSession:_session dataTask:self willCacheResponse:proposed completionHandler:store];
        else
            store(proposed);
    }];
}

// 304: the stored response is the result, with the fields that came now (RFC 9111 3.2).
- (void)_deliverRevalidatedResponse
{
    NSHTTPURLResponse *update = [_notModifiedResponse autorelease];
    NSCachedURLResponse *stale = [_staleResponse autorelease];
    _notModifiedResponse = nil;
    _staleResponse = nil;
    NSHTTPURLResponse *old = (NSHTTPURLResponse *)[stale response];
    NSDictionary *newFields = [update allHeaderFields];
    NSMutableDictionary *fields = [NSMutableDictionary dictionary];
    for (NSString *name in [old allHeaderFields])
    {
        if ([update valueForHTTPHeaderField:name] == nil || [[name lowercaseString] hasPrefix:@"content-"])
            [fields setObject:[[old allHeaderFields] objectForKey:name] forKey:name];
    }
    for (NSString *name in newFields)
    {
        if (![[name lowercaseString] hasPrefix:@"content-"] && [name caseInsensitiveCompare:@"Transfer-Encoding"] != NSOrderedSame)
            [fields setObject:[newFields objectForKey:name] forKey:name];
    }
    NSHTTPURLResponse *response = [[[NSHTTPURLResponse alloc] initWithURL:[old URL] statusCode:[old statusCode] HTTPVersion:@"HTTP/1.1" headerFields:fields] autorelease];
    NSData *body = [stale data];
    NSCachedURLResponse *renewed = [[[NSCachedURLResponse alloc] initWithResponse:response data:body userInfo:[stale userInfo] storagePolicy:[stale storagePolicy]] autorelease];
    NSURLCache *cache = [[self _configuration] URLCache];
    [_session _addDelegateBlock:^{
        [cache storeCachedResponse:renewed forDataTask:self];
    }];
    [self _localTransferDidLoad:body response:response error:nil];
}

// The fields that ask for the rest of a download, or whether a stored response still holds.
- (NSDictionary *)_loadHeaders
{
    NSMutableDictionary *headers = [NSMutableDictionary dictionary];
    if (_resumeState != nil)
    {
        [headers setObject:[NSString stringWithFormat:@"bytes=%lu-", (unsigned long)[[_resumeState objectForKey:kResumeBody] length]] forKey:@"Range"];
        [headers setObject:[_resumeState objectForKey:kResumeValidator] forKey:@"If-Range"];
        [headers setObject:@"identity" forKey:@"Accept-Encoding"];
    }
    NSHTTPURLResponse *stale = (NSHTTPURLResponse *)[_staleResponse response];
    if ([stale valueForHTTPHeaderField:@"ETag"] != nil)
        [headers setObject:[stale valueForHTTPHeaderField:@"ETag"] forKey:@"If-None-Match"];
    if ([stale valueForHTTPHeaderField:@"Last-Modified"] != nil)
        [headers setObject:[stale valueForHTTPHeaderField:@"Last-Modified"] forKey:@"If-Modified-Since"];
    return headers;
}

- (const _NSURLSessionCurlAPI *)_curl
{
    NSString *unused;
    return _NSURLSessionCurlGetAPI(&unused);
}

- (void)_updatePause
{
    if (_easy == NULL)
    {
        [self _deliverProtocolEvents];
        return;
    }
    BOOL suspended;
    @synchronized(self)
    {
        suspended = _suspendCount > 0;
    }
    int mask = suspended ? CURLPAUSE_ALL :
        (_writePaused ? CURLPAUSE_RECV : CURLPAUSE_CONT) | (_upload.waiting ? CURLPAUSE_SEND : CURLPAUSE_CONT);
    [self _curl]->easy_pause(_easy, mask);
}

- (void)_releaseEasy
{
    const _NSURLSessionCurlAPI *curl = [self _curl];
    if (_easy != NULL)
    {
        curl->easy_cleanup(_easy);
        _easy = NULL;
    }
    if (_headerList != NULL)
    {
        curl->slist_free_all(_headerList);
        _headerList = NULL;
    }
    [_uploadBody release];
    _uploadBody = nil;
    if (_bodyStreamScheduled)
    {
        [_bodyStream setDelegate:nil];
        [_bodyStream removeFromRunLoop:[NSRunLoop currentRunLoop] forMode:kBodyStreamMode];
        _bodyStreamScheduled = NO;
    }
    _bodyStreamEnded = NO;
    if (_sendsStream)
        [_bodyStream close];
    _upload.waiting = 0;
}

- (void)_abortTransfer
{
    [self _detachProtocol];
    if (_easy != NULL)
        _NSURLSessionCurlRemoveHandle(_easy);
    [self _releaseEasy];
}

- (void)_setCurrentRequest:(NSURLRequest *)request
{
    @synchronized(self)
    {
        if (request != _currentRequest)
        {
            [_currentRequest release];
            _currentRequest = [request copy];
        }
    }
}

- (NSTimeInterval)_idleTimeoutForRequest:(NSURLRequest *)request
{
    // NSURLRequest cannot tell whether its timeout was set explicitly, so the
    // default value defers to the session configuration.
    NSTimeInterval timeout = [request timeoutInterval];
    if (timeout == [NSURLRequest defaultTimeoutInterval])
        timeout = [[self _configuration] timeoutIntervalForRequest];
    return timeout;
}

- (struct curl_slist *)_headerListForRequest:(NSURLRequest *)request cookieHeader:(NSString *)cookieHeader
{
    const _NSURLSessionCurlAPI *curl = [self _curl];
    NSMutableDictionary *headers = [NSMutableDictionary dictionary];
    NSMutableSet *lowercaseNames = [NSMutableSet set];
    NSDictionary *sources[4] = { _appleIDHeaders, [self _loadHeaders], [request allHTTPHeaderFields], [[self _configuration] HTTPAdditionalHeaders] };
    for (int i = 0; i < 4; i++)
    {
        for (NSString *name in sources[i])
        {
            if (!isValidHeaderField(name, [sources[i] objectForKey:name]))
                continue;
            NSString *lowercase = [name lowercaseString];
            if ([lowercaseNames containsObject:lowercase])
                continue;
            // The delegate's credential takes the place of the request's.
            if (_sentCredential && [lowercase isEqualToString:@"authorization"])
                continue;
            // libcurl frames a stream body itself.
            if (_sendsStream && ([lowercase isEqualToString:@"content-length"] || [lowercase isEqualToString:@"transfer-encoding"]))
                continue;
            [lowercaseNames addObject:lowercase];
            [headers setObject:[sources[i] objectForKey:name] forKey:name];
        }
    }
    if ([cookieHeader length] != 0 && ![lowercaseNames containsObject:@"cookie"])
        [headers setObject:cookieHeader forKey:@"Cookie"];

    struct curl_slist *list = NULL;
    for (NSString *name in headers)
    {
        NSString *value = [headers objectForKey:name];
        // "Name;" is libcurl's spelling of a header with an empty value.
        NSString *line = [value length] != 0 ? [NSString stringWithFormat:@"%@: %@", name, value] : [name stringByAppendingString:@";"];
        list = curl->slist_append(list, [line UTF8String]);
    }
    if (![lowercaseNames containsObject:@"expect"])
        list = curl->slist_append(list, "Expect:");
    if (![lowercaseNames containsObject:@"user-agent"])
        list = curl->slist_append(list, [[@"User-Agent: " stringByAppendingString:_NSURLSessionDefaultUserAgent()] UTF8String]);
    return list;
}

- (void)_startTransferWithRequest:(NSURLRequest *)request
{
    if (_finished)
        return;
    [self _setCurrentRequest:request];
    _pendingStatusCode = 0;
    [_pendingHeaderLines removeAllObjects];
    _writePaused = NO;
    _transferDoneWhileAwaiting = NO;
    [_staleResponse release];
    _staleResponse = nil;
    [_cacheBody release];
    _cacheBody = nil;

    NSArray *classes = [self _protocolClasses];
    if ([classes count] == 0)
        [self _startOwnTransferWithRequest:request];
    else
        [self _offerRequest:request toProtocolClasses:classes];
}

- (NSArray *)_protocolClasses
{
    NSURLSessionConfiguration *configuration = [self _configuration];
    if ([configuration identifier] != nil)
        return nil; // documented: background sessions do not use them
    NSArray *classes = [configuration protocolClasses];
    return [[_session _registeredProtocolClasses] arrayByAddingObjectsFromArray:classes != nil ? classes : [NSArray array]];
}

- (NSURLRequest *)_protocolRequest
{
    @synchronized(self)
    {
        NSURLRequest *request = _protocolRequest != nil ? _protocolRequest : _currentRequest;
        return [[request retain] autorelease];
    }
}

- (void)_setProtocolRequest:(NSURLRequest *)request
{
    @synchronized(self)
    {
        [request retain];
        [_protocolRequest release];
        _protocolRequest = request;
    }
}

// The request with the session's additional headers. Its body is a stream: a protocol of an NSURLSession never finds it
// in HTTPBody (as OHHTTPStubs documents for macOS).
- (NSURLRequest *)_makeProtocolRequest:(NSURLRequest *)request
{
    NSMutableURLRequest *result = [[request mutableCopy] autorelease];
    NSDictionary *headers = [[self _configuration] HTTPAdditionalHeaders];
    for (NSString *name in headers)
    {
        if (isValidHeaderField(name, [headers objectForKey:name]) && [request valueForHTTPHeaderField:name] == nil)
            [result setValue:[headers objectForKey:name] forHTTPHeaderField:name];
    }
    NSData *body = _taskBody != nil ? _taskBody : [request HTTPBody];
    if (body != nil)
        [result setHTTPBodyStream:[NSInputStream inputStreamWithData:body]];
    return result;
}

// The first class that takes the request loads it, and the session itself if none does.
- (void)_offerRequest:(NSURLRequest *)request toProtocolClasses:(NSArray *)classes
{
    NSUInteger serial = ++_loadSerial;
    NSURLRequest *offered = [self _makeProtocolRequest:request];
    [self _setProtocolRequest:offered];
    NSURLSessionTask *task = _downloadTask != nil ? _downloadTask : self;
    [task retain]; // a download task is not held by the block
    _NSURLSessionProtocolPerform(^{
        _NSURLSessionProtocolClient *client = nil;
        NSURLProtocol *protocol = nil;
        for (Class candidate in classes)
        {
            if (![candidate canInitWithTask:task])
                continue;
            NSURLRequest *canonical = [candidate canonicalRequestForRequest:offered];
            if (canonical != nil)
                [self _setProtocolRequest:canonical];
            client = [[_NSURLSessionProtocolClient alloc] initWithTask:self];
            protocol = [[candidate alloc] initWithTask:task cachedResponse:nil client:client];
            break;
        }
        _NSURLSessionCurlPerform(^{
            if (_finished || serial != _loadSerial)
            {
                [client _detach];
                [protocol release];
                [client release];
            }
            else if (protocol == nil)
            {
                [client release];
                [self _startOwnTransferWithRequest:request];
            }
            else
            {
                _protocol = protocol;
                _protocolClient = client;
                _protocolActivity = CFAbsoluteTimeGetCurrent();
                [self _startResourceTimeout];
                [self _expireProtocolLoad:serial];
                _NSURLSessionProtocolPerform(^{
                    [protocol startLoading];
                });
            }
            [task release];
        });
    });
}

- (void)_detachProtocol
{
    if (_protocol == nil)
        return;
    NSURLProtocol *protocol = _protocol;
    _NSURLSessionProtocolClient *client = _protocolClient;
    _protocol = nil;
    _protocolClient = nil;
    _loadSerial++;
    [_protocolEvents removeAllObjects];
    if (_protocolTimer != NULL)
    {
        dispatch_source_cancel(_protocolTimer);
        dispatch_release(_protocolTimer);
        _protocolTimer = NULL;
    }
    [client _detach];
    _NSURLSessionProtocolPerform(^{
        [protocol stopLoading];
        [protocol release];
        [client release];
    });
}

- (BOOL)_holdsProtocolEvents
{
    @synchronized(self)
    {
        return _awaitingDisposition || _suspendCount > 0;
    }
}

- (void)_protocolEvent:(void (^)(void))event
{
    _protocolActivity = CFAbsoluteTimeGetCurrent();
    if (_protocolEvents == nil)
        _protocolEvents = [[NSMutableArray alloc] init];
    void (^copy)(void) = [event copy];
    [_protocolEvents addObject:copy];
    [copy release];
    [self _deliverProtocolEvents];
}

- (void)_deliverProtocolEvents
{
    while (!_finished && [_protocolEvents count] != 0 && ![self _holdsProtocolEvents])
    {
        void (^event)(void) = [[[_protocolEvents objectAtIndex:0] retain] autorelease];
        [_protocolEvents removeObjectAtIndex:0];
        event();
    }
}

- (void)_expireProtocolLoad:(NSUInteger)serial
{
    if (_finished || serial != _loadSerial)
        return;
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if ([self _holdsProtocolEvents])
        _protocolActivity = now;
    NSTimeInterval idle = [self _idleTimeoutForRequest:_currentRequest];
    CFAbsoluteTime deadline = idle > 0 ? _protocolActivity + idle : INFINITY;
    if (_resourceDeadline != 0)
        deadline = fmin(deadline, _resourceDeadline);
    if (deadline <= now)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorTimedOut description:@"The request timed out."]];
        return;
    }
    if (deadline == INFINITY)
        return;
    if (_protocolTimer == NULL)
    {
        _protocolTimer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0));
        dispatch_source_set_event_handler(_protocolTimer, ^{
            _NSURLSessionCurlPerform(^{
                [self _expireProtocolLoad:serial];
            });
        });
        dispatch_resume(_protocolTimer);
    }
    dispatch_source_set_timer(_protocolTimer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)((deadline - now) * NSEC_PER_SEC)), DISPATCH_TIME_FOREVER, 0);
}

- (void)_protocolRedirectedToRequest:(NSURLRequest *)request response:(NSURLResponse *)response
{
    [self _detachProtocol];
    _redirectRequest = [request copy];
    _redirectResponse = [(NSHTTPURLResponse *)response retain];
    [self _followRedirect];
}

- (void)_protocolReceivedChallenge:(NSURLAuthenticationChallenge *)challenge
{
    id <NSURLAuthenticationChallengeSender> sender = [challenge sender];
    NSURLSessionTask *delegateTask = _downloadTask != nil ? _downloadTask : self;
    void (^answer)(NSURLSessionAuthChallengeDisposition, NSURLCredential *) = ^(NSURLSessionAuthChallengeDisposition disposition, NSURLCredential *credential) {
        _NSURLSessionProtocolPerform(^{
            if (disposition == NSURLSessionAuthChallengeUseCredential && credential != nil)
                [sender useCredential:credential forAuthenticationChallenge:challenge];
            else if (disposition == NSURLSessionAuthChallengeCancelAuthenticationChallenge)
                [sender cancelAuthenticationChallenge:challenge];
            else if (disposition == NSURLSessionAuthChallengePerformDefaultHandling && [sender respondsToSelector:@selector(performDefaultHandlingForAuthenticationChallenge:)])
                [sender performDefaultHandlingForAuthenticationChallenge:challenge];
            else if (disposition == NSURLSessionAuthChallengeRejectProtectionSpace && [sender respondsToSelector:@selector(rejectProtectionSpaceAndContinueWithChallenge:)])
                [sender rejectProtectionSpaceAndContinueWithChallenge:challenge];
            else
                [sender continueWithoutCredentialForAuthenticationChallenge:challenge];
        });
    };
    id delegate = [_session _delegateForTask:delegateTask respondingTo:@selector(URLSession:task:didReceiveChallenge:completionHandler:)];
    if (delegate == nil)
    {
        answer(NSURLSessionAuthChallengePerformDefaultHandling, nil);
        return;
    }
    [_session _addDelegateBlock:^{
        [delegate URLSession:_session task:delegateTask didReceiveChallenge:challenge completionHandler:answer];
    }];
}

- (void)_startOwnTransferWithRequest:(NSURLRequest *)request
{
    NSURL *url = [request URL];
    NSString *scheme = [[url scheme] lowercaseString];
    if ([scheme isEqualToString:@"file"] || [scheme isEqualToString:@"data"])
    {
        [self _startLocalTransferWithRequest:request];
        return;
    }
    if (!([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"]))
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorUnsupportedURL description:@"unsupported URL"]];
        return;
    }
    [self _startCachedTransferWithRequest:request];
}

- (void)_startHTTPTransferWithRequest:(NSURLRequest *)request
{
    if (_taskBodyError != nil)
    {
        NSMutableDictionary *info = [NSMutableDictionary dictionaryWithDictionary:[[self _errorWithCode:NSURLErrorCannotOpenFile description:@"cannot read the file to upload"] userInfo]];
        [info setObject:_taskBodyError forKey:NSUnderlyingErrorKey];
        [self _finishWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCannotOpenFile userInfo:info]];
        return;
    }
    _sendsStream = _taskBody == nil && (_streamedUploadTask || [request HTTPBodyStream] != nil);
    if (!_sendsStream)
    {
        [self _sendRequest:request];
        return;
    }

    // A stream is read once: sending it again takes a new one.
    NSInputStream *stream = _streamedUploadTask ? nil : [request HTTPBodyStream];
    if (stream != nil && ![_sentBodyStreams containsObject:stream])
    {
        [self _sendRequest:request withBodyStream:stream];
        return;
    }
    // A download task wraps this data task: task-level delegate callbacks name the download task.
    NSURLSessionTask *delegateTask = _downloadTask != nil ? _downloadTask : self;
    id delegate = [_session _delegateForTask:delegateTask respondingTo:@selector(URLSession:task:needNewBodyStream:)];
    if (delegate == nil)
    {
        [self _sendRequest:request withBodyStream:nil];
        return;
    }
    [_session _addDelegateBlock:^{
        // Read and set on the transport thread.
        __block BOOL answered = NO;
        [delegate URLSession:_session task:delegateTask needNewBodyStream:^(NSInputStream *newStream) {
            NSInputStream *retained = [newStream retain];
            _NSURLSessionCurlPerform(^{
                if (!answered)
                {
                    answered = YES;
                    [self _sendRequest:request withBodyStream:retained];
                }
                [retained release];
            });
        }];
    }];
}

// file: and data: URLs are loaded by NSURLConnection, which also makes their errors;
// the result goes to the task as an HTTP response and body do.
- (void)_startLocalTransferWithRequest:(NSURLRequest *)request
{
    _sendsStream = NO;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSURLResponse *response = nil;
        NSError *error = nil;
        NSData *body = [NSURLConnection sendSynchronousRequest:request returningResponse:&response error:&error];
        _NSURLSessionCurlPerform(^{
            [self _localTransferDidLoad:body response:response error:error];
        });
        [pool drain];
    });
}

- (void)_localTransferDidLoad:(NSData *)body response:(NSURLResponse *)response error:(NSError *)error
{
    if (_finished)
        return;
    if (body == nil || response == nil)
    {
        NSError *failure = [self _errorWithCode:error != nil ? [error code] : NSURLErrorUnknown
            description:[error localizedDescription]];
        // a data: URL that cannot be read fails in CFNetwork's domain
        if (error != nil)
            failure = [NSError errorWithDomain:[error domain] code:[error code] userInfo:[failure userInfo]];
        [self _finishWithError:failure];
        return;
    }
    [self _deliverResponse:response];
    // Delivered when the transfer ends, after the delegate has allowed the response.
    if ([body length] != 0)
        _redirectBody = [[NSMutableData alloc] initWithData:body];
    if (_awaitingDisposition)
    {
        _transferDoneWhileAwaiting = YES;
        _doneCode = CURLE_OK;
        return;
    }
    [self _transferDoneWithCode:CURLE_OK];
}

- (void)_sendRequest:(NSURLRequest *)request withBodyStream:(NSInputStream *)stream
{
    if (_finished)
        return;
    if (stream == nil)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorRequestBodyStreamExhausted description:@"no new request body stream"]];
        return;
    }
    [stream retain];
    [_bodyStream release];
    _bodyStream = stream;
    if (_sentBodyStreams == nil)
        _sentBodyStreams = [[NSMutableArray alloc] init];
    [_sentBodyStreams addObject:stream];
    [self _sendRequest:request];
}

- (void)_sendRequest:(NSURLRequest *)request
{
    if (_appleIDContext == nil || _appleIDHeadersDecided)
    {
        _appleIDHeadersDecided = NO;
        [self _openTransferWithRequest:request];
        return;
    }
    [self _askAppleIDContext:nil answer:^(BOOL proceed, NSDictionary *headers, NSURLRequest *unused) {
        if (!proceed)
        {
            [self _finishWithError:[self _errorWithCode:NSURLErrorCancelled description:@"cancelled"]];
            return;
        }
        [_appleIDHeaders release];
        _appleIDHeaders = [headers retain];
        [self _openTransferWithRequest:request];
    }];
}

- (void)_openTransferWithRequest:(NSURLRequest *)request
{
    NSHTTPCookieStorage *cookieStorage = _NSURLSessionCookieStorageForRequest([self _configuration], request);
    if (cookieStorage == nil || _NSURLSessionHasCookieHeader([self _configuration], request))
    {
        [self _openTransferWithRequest:request cookieHeader:nil];
        return;
    }
    _NSURLSessionGetCookieHeader(cookieStorage, self, ^(NSString *header) {
        [self _openTransferWithRequest:request cookieHeader:header];
    });
}

- (void)_startResourceTimeout
{
    NSTimeInterval timeout = [[self _configuration] timeoutIntervalForResource];
    if (_resourceDeadline == 0 && timeout > 0)
        _resourceDeadline = CFAbsoluteTimeGetCurrent() + timeout;
}

- (void)_openTransferWithRequest:(NSURLRequest *)request cookieHeader:(NSString *)cookieHeader
{
    if (_finished)
        return;
    NSURL *url = [request URL];
    NSString *scheme = [[url scheme] lowercaseString];
    NSURLSessionConfiguration *configuration = [self _configuration];
    [self _startResourceTimeout];
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if (_resourceDeadline != 0 && now >= _resourceDeadline)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorTimedOut description:@"The resource timeout expired"]];
        return;
    }

    const _NSURLSessionCurlAPI *curl = [self _curl];
    CURL *easy = curl->easy_init();
    if (easy == NULL)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorUnknown description:@"curl_easy_init failed"]];
        return;
    }
    _easy = easy;
    if (_curlErrorBuffer == NULL)
        _curlErrorBuffer = malloc(CURL_ERROR_SIZE);
    _curlErrorBuffer[0] = '\0';

    curl->easy_setopt(easy, CURLOPT_URL, [[url absoluteString] UTF8String]);
    curl->easy_setopt(easy, CURLOPT_PRIVATE, self);
    curl->easy_setopt(easy, CURLOPT_ERRORBUFFER, _curlErrorBuffer);
    curl->easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl->easy_setopt(easy, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
    curl->easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 0L);
    curl->easy_setopt(easy, CURLOPT_SUPPRESS_CONNECT_HEADERS, 1L);
    curl->easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");
    curl->easy_setopt(easy, CURLOPT_HEADERFUNCTION, headerCallback);
    curl->easy_setopt(easy, CURLOPT_HEADERDATA, self);
    curl->easy_setopt(easy, CURLOPT_WRITEFUNCTION, writeCallback);
    curl->easy_setopt(easy, CURLOPT_WRITEDATA, self);

    // libcurl's TLS backend decides server trust, using libcurl's CA bundle
    // (/etc/ssl/cert.pem) as the only anchors; SecTrust, the keychain and
    // its trust settings are not consulted. A server that fails verification
    // ends the task with NSURLErrorServerCertificateUntrusted. Without a
    // SecTrustRef for the connection, delegates are not offered
    // NSURLAuthenticationMethodServerTrust challenges.
    if (_NSURLSessionTLSConfigure(easy, curl->easy_setopt, curl->easy_getinfo, _NSURLSessionTLSVersionsOfConfiguration(configuration)) != CURLE_OK &&
        [scheme isEqualToString:@"https"])
    {
        [self _releaseEasy];
        [self _finishWithError:[self _errorWithCode:NSURLErrorSecureConnectionFailed description:@"unsupported TLS version"]];
        return;
    }

    NSString *method = [[request HTTPMethod] uppercaseString];
    NSData *body = _sendsStream ? nil : (_taskBody != nil ? _taskBody : [request HTTPBody]);
    int64_t bodyLength = [body length];
    const char *bodyHeader = NULL;
    BOOL reportsProgress = _sendsStream || bodyLength != 0;
    if (_sendsStream)
    {
        if ([_bodyStream streamStatus] == NSStreamStatusNotOpen)
            [_bodyStream open];
        bodyLength = _NSURLSessionUploadParseLength([[request valueForHTTPHeaderField:@"Content-Length"] UTF8String]);
        _upload = (_NSURLSessionUpload){ .read = readBodyStream, .info = self, .length = bodyLength };
        _bodyWaitStart = 0;
        bodyHeader = _NSURLSessionUploadConfigure(&_upload, easy, curl->easy_setopt);
        if (![method isEqualToString:@"POST"])
            curl->easy_setopt(easy, CURLOPT_CUSTOMREQUEST, [method UTF8String]);
    }
    else if (bodyLength != 0)
    {
        _uploadBody = [body retain];
        curl->easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)[body length]);
        curl->easy_setopt(easy, CURLOPT_POSTFIELDS, [body bytes]);
        if (![method isEqualToString:@"POST"])
            curl->easy_setopt(easy, CURLOPT_CUSTOMREQUEST, [method UTF8String]);
    }
    else if ([method isEqualToString:@"GET"])
    {
        curl->easy_setopt(easy, CURLOPT_HTTPGET, 1L);
    }
    else if ([method isEqualToString:@"HEAD"])
    {
        curl->easy_setopt(easy, CURLOPT_NOBODY, 1L);
    }
    else if ([method isEqualToString:@"POST"])
    {
        curl->easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)0);
        curl->easy_setopt(easy, CURLOPT_POSTFIELDS, "");
    }
    else
    {
        curl->easy_setopt(easy, CURLOPT_CUSTOMREQUEST, [method UTF8String]);
    }
    if (reportsProgress)
    {
        curl->easy_setopt(easy, CURLOPT_NOPROGRESS, 0L);
        curl->easy_setopt(easy, CURLOPT_XFERINFOFUNCTION, progressCallback);
        curl->easy_setopt(easy, CURLOPT_XFERINFODATA, self);
    }
    @synchronized(self)
    {
        _countOfBytesSent = 0;
        // -1 is NSURLSessionTransferSizeUnknown.
        _countOfBytesExpectedToSend = bodyLength;
    }

    _sentCredential = _credential != nil && _NSURLSessionAuthApply(easy, curl->easy_setopt, _credentialMethod,
        [[_credential user] UTF8String], [[_credential password] UTF8String], originOfURL(_credentialURL), originOfURL(url));
    _expectsDigestChallenge = _sentCredential && _credentialMethod == _NSURLSessionAuthDigest;

    _headerList = [self _headerListForRequest:request cookieHeader:cookieHeader];
    if (bodyHeader != NULL)
        _headerList = curl->slist_append(_headerList, bodyHeader);
    curl->easy_setopt(easy, CURLOPT_HTTPHEADER, _headerList);

    // A preconnect task only opens the connection (and does the TLS handshake); it completes
    // without sending the request, so it has no response. Observed on macOS 26.7.3; test:
    // nsurlsessiontask-preconnect.
    if ([_settings preconnect])
        curl->easy_setopt(easy, CURLOPT_CONNECT_ONLY, 1L);
    int64_t bytesPerSecond = [_settings bytesPerSecondLimit];
    if (bytesPerSecond > 0)
        curl->easy_setopt(easy, CURLOPT_MAX_RECV_SPEED_LARGE, (curl_off_t)bytesPerSecond);

    NSTimeInterval idle = [self _idleTimeoutForRequest:request];
    if (idle > 0)
    {
        curl->easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, (long)(idle * 1000));
        curl->easy_setopt(easy, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl->easy_setopt(easy, CURLOPT_LOW_SPEED_TIME, (long)ceil(idle));
    }
    if (_resourceDeadline != 0)
        curl->easy_setopt(easy, CURLOPT_TIMEOUT_MS, (long)ceil((_resourceDeadline - now) * 1000));

    CURLMcode added = _NSURLSessionCurlAddHandle(easy);
    if (added != CURLM_OK)
    {
        [self _releaseEasy];
        [self _finishWithError:[self _errorWithCode:NSURLErrorUnknown description:[NSString stringWithFormat:@"curl_multi_add_handle failed (%d)", added]]];
        return;
    }
    [self _updatePause];
}

// Called by libcurl, on the transport thread that every transfer shares, so it
// reads only what the stream already has.
- (long)_readBodyStream:(char *)buffer length:(size_t)length
{
    NSStreamStatus status = [_bodyStream streamStatus];
    if (status == NSStreamStatusError || status == NSStreamStatusClosed)
        return _NSURLSessionUploadSourceError;
    if (status == NSStreamStatusAtEnd)
        return _NSURLSessionUploadSourceEnd;
    if (status == NSStreamStatusOpening || ![_bodyStream hasBytesAvailable])
    {
        // hasBytesAvailable may stay NO on a stream that has ended until it is
        // read, which could block; a scheduled stream reports the end.
        if (_bodyStreamEnded && status != NSStreamStatusOpening)
            return _NSURLSessionUploadSourceEnd;
        if (!_bodyStreamScheduled && canScheduleStream(_bodyStream))
        {
            [_bodyStream setDelegate:self];
            [_bodyStream scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:kBodyStreamMode];
            _bodyStreamScheduled = YES;
        }
        if (_bodyWaitStart == 0)
            _bodyWaitStart = CFAbsoluteTimeGetCurrent();
        [self _resumeBodyLater];
        return _NSURLSessionUploadSourceWait;
    }
    _bodyWaitStart = 0;
    NSInteger count = [_bodyStream read:(uint8_t *)buffer maxLength:length];
    return count < 0 ? _NSURLSessionUploadSourceError : count;
}

- (void)stream:(NSStream *)stream handleEvent:(NSStreamEvent)event
{
    // Not HasBytesAvailable: it can be late, with nothing left to read.
    if (event == NSStreamEventEndEncountered)
        _bodyStreamEnded = YES;
}

// The transport thread does not sit in a run loop, so a paused upload runs its
// streams' events and looks at its stream again shortly.
- (void)_resumeBodyLater
{
    void *easy = _easy;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_MSEC), dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        _NSURLSessionCurlPerform(^{
            [self _resumeBodyOfTransfer:easy];
        });
    });
}

- (void)_resumeBodyOfTransfer:(void *)easy
{
    if (_easy != easy || !(_upload.waiting || _upload.rejected))
        return;
    BOOL suspended;
    @synchronized(self)
    {
        suspended = _suspendCount > 0;
    }
    // Until the response ends, whatever pause the read callback set is lifted.
    if (_upload.rejected)
    {
        if (!suspended)
        {
            _upload.waiting = 0;
            [self _updatePause];
        }
        [self _resumeBodyLater];
        return;
    }
    CFRunLoopRunInMode((CFStringRef)kBodyStreamMode, 0, false);
    NSStreamStatus status = [_bodyStream streamStatus];
    if (!suspended && status != NSStreamStatusOpening &&
        (status != NSStreamStatusOpen || [_bodyStream hasBytesAvailable] || _bodyStreamEnded))
    {
        _upload.waiting = 0;
        [self _updatePause];
        return;
    }
    // A stream with nothing to send is an idle transfer.
    if (suspended)
        _bodyWaitStart = CFAbsoluteTimeGetCurrent();
    NSTimeInterval idle = [self _idleTimeoutForRequest:_currentRequest];
    if (idle > 0 && CFAbsoluteTimeGetCurrent() - _bodyWaitStart >= idle)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorTimedOut description:@"the request body stream stalled"]];
        return;
    }
    [self _resumeBodyLater];
}

- (void)_receivedHeaderLine:(const char *)bytes length:(size_t)length
{
    NSString *raw = [[NSString alloc] initWithBytes:bytes length:length encoding:NSISOLatin1StringEncoding];
    NSString *line = [raw stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"\r\n"]];
    [raw release];

    if ([line hasPrefix:@"HTTP/"])
    {
        NSArray *parts = [line componentsSeparatedByString:@" "];
        if ([parts count] < 2)
            return;
        [_pendingHTTPVersion release];
        _pendingHTTPVersion = [[parts objectAtIndex:0] copy];
        _pendingStatusCode = [[parts objectAtIndex:1] integerValue];
        [_pendingHeaderLines removeAllObjects];
        // libcurl answered a held 401 itself.
        if (_redirectRequest == nil && [_redirectResponse statusCode] == 401)
        {
            [_redirectResponse release];
            _redirectResponse = nil;
            [_redirectBody release];
            _redirectBody = nil;
            _asksAppleIDContext = NO;
        }
        return;
    }
    // Trailers after a chunked body arrive with no status line before them.
    if (_pendingStatusCode == 0)
        return;
    if ([line length] == 0)
    {
        if (_pendingStatusCode >= 100 && _pendingStatusCode < 200)
            return;
        [self _headersComplete];
        return;
    }
    unichar first = [line characterAtIndex:0];
    if ((first == ' ' || first == '\t') && [_pendingHeaderLines count] != 0)
    {
        NSString *folded = [[_pendingHeaderLines lastObject] stringByAppendingFormat:@" %@", [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]]];
        [_pendingHeaderLines replaceObjectAtIndex:[_pendingHeaderLines count] - 1 withObject:folded];
        return;
    }
    [_pendingHeaderLines addObject:line];
}

- (NSDictionary *)_pendingHeaderFields
{
    NSMutableDictionary *fields = [NSMutableDictionary dictionary];
    NSMutableDictionary *namesByLowercase = [NSMutableDictionary dictionary];
    NSCharacterSet *whitespace = [NSCharacterSet whitespaceCharacterSet];
    for (NSString *line in _pendingHeaderLines)
    {
        NSRange colon = [line rangeOfString:@":"];
        if (colon.location == NSNotFound)
            continue;
        NSString *name = [[line substringToIndex:colon.location] stringByTrimmingCharactersInSet:whitespace];
        NSString *value = [[line substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:whitespace];
        NSString *existingName = [namesByLowercase objectForKey:[name lowercaseString]];
        if (existingName != nil)
        {
            NSString *joined = [NSString stringWithFormat:@"%@, %@", [fields objectForKey:existingName], value];
            [fields setObject:joined forKey:existingName];
        }
        else
        {
            [namesByLowercase setObject:name forKey:[name lowercaseString]];
            [fields setObject:value forKey:name];
        }
    }
    return fields;
}

- (NSURLRequest *)_redirectRequestForResponse:(NSHTTPURLResponse *)response
{
    NSInteger status = [response statusCode];
    if (!isRedirectStatus(status))
        return nil;
    NSString *location = [[response allHeaderFields] objectForKey:@"Location"];
    if (location == nil)
        return nil;
    NSURL *target = [[NSURL URLWithString:location relativeToURL:[_currentRequest URL]] absoluteURL];
    if (target == nil)
        return nil;

    NSMutableURLRequest *request = [[_currentRequest mutableCopy] autorelease];
    [request setURL:target];
    NSMutableSet *dropped = [NSMutableSet set];
    if (!isSameOrigin([_currentRequest URL], target))
        [dropped addObjectsFromArray:@[ @"authorization", @"cookie" ]];
    NSString *method = [[request HTTPMethod] uppercaseString];
    if ((status == 303 && ![method isEqualToString:@"HEAD"]) ||
        ((status == 301 || status == 302) && [method isEqualToString:@"POST"]))
    {
        [request setHTTPMethod:@"GET"];
        [request setHTTPBody:nil];
        [request setHTTPBodyStream:nil];
        _streamedUploadTask = NO;
        [_taskBody release];
        _taskBody = nil;
        [dropped addObjectsFromArray:@[ @"content-type", @"content-length", @"transfer-encoding" ]];
    }
    if ([dropped count] != 0)
    {
        NSMutableDictionary *headers = [NSMutableDictionary dictionary];
        NSDictionary *current = [request allHTTPHeaderFields];
        for (NSString *name in current)
        {
            if (![dropped containsObject:[name lowercaseString]])
                [headers setObject:[current objectForKey:name] forKey:name];
        }
        [request setAllHTTPHeaderFields:headers];
    }
    return request;
}

- (void)_headersComplete
{
    NSHTTPURLResponse *response = [[[NSHTTPURLResponse alloc] initWithURL:[_currentRequest URL]
                                                              statusCode:_pendingStatusCode
                                                             HTTPVersion:_pendingHTTPVersion
                                                            headerFields:[self _pendingHeaderFields]] autorelease];
    _pendingStatusCode = 0;
    [_pendingHeaderLines removeAllObjects];

    // The body still follows libcurl's first Digest round.
    if (!_NSURLSessionAuthIsDigestRound(&_expectsDigestChallenge, [response statusCode]) && _sendsStream)
    {
        _NSURLSessionUploadResponseArrived(&_upload, [response statusCode]);
        // A waiting upload is being polled already.
        if (_upload.rejected && !_upload.waiting)
            [self _resumeBodyLater];
    }

    // Held until the transfer ends, to ask the context then.
    if (_appleIDContext != nil && [[_session _appleIDStatusCodes] containsObject:[NSNumber numberWithInteger:[response statusCode]]])
    {
        _redirectResponse = [response retain];
        _redirectBody = [[NSMutableData alloc] init];
        _asksAppleIDContext = YES;
        return;
    }

    // the cookies of every response, redirects included
    _NSURLSessionStoreResponseCookies(_NSURLSessionCookieStorageForRequest([self _configuration], _currentRequest), self, response);

    if (_staleResponse != nil && [response statusCode] == 304)
    {
        _notModifiedResponse = [response retain];
        return;
    }

    NSURLRequest *redirect = [self _redirectRequestForResponse:response];
    if (redirect != nil)
    {
        _redirectRequest = [redirect retain];
        _redirectResponse = [response retain];
        // Kept in case the delegate declines the redirect.
        if ([_session _delegateForTask:self respondingTo:@selector(URLSession:task:willPerformHTTPRedirection:newRequest:completionHandler:)] != nil)
            _redirectBody = [[NSMutableData alloc] init];
        return;
    }
    // A 401 is held until the transfer ends, to look for a credential and ask the delegate then.
    _NSURLSessionAuthChallenge challenge;
    if ([response statusCode] == 401 &&
        ([[self _configuration] URLCredentialStorage] != nil ||
            [_session _delegateForTask:self respondingTo:@selector(URLSession:task:didReceiveChallenge:completionHandler:)] != nil) &&
        _NSURLSessionAuthParse(challengeField(response), &challenge, 1) != 0)
    {
        _redirectResponse = [response retain];
        _redirectBody = [[NSMutableData alloc] init];
        return;
    }
    if (_resumeState != nil && ![self _resumeWithResponse:response])
    {
        // Not from inside libcurl's callback.
        _NSURLSessionCurlPerform(^{
            [self _finishWithError:[self _errorWithCode:NSURLErrorBadServerResponse description:@"the server sent another range"]];
        });
        return;
    }
    [self _startCachingResponse:response];
    [self _deliverResponse:response];
}

- (void)_deliverResponse:(NSURLResponse *)response
{
    @synchronized(self)
    {
        [_response release];
        _response = [response retain];
        _countOfBytesExpectedToReceive = [response expectedContentLength];
        if (_resumeOffset != 0)
        {
            _countOfBytesReceived = _resumeOffset;
            if (_countOfBytesExpectedToReceive >= 0)
                _countOfBytesExpectedToReceive += _resumeOffset;
        }
    }
    if (_completionHandler != nil)
        return;
    id delegate = [_session _delegateForTask:self respondingTo:@selector(URLSession:dataTask:didReceiveResponse:completionHandler:)];
    if (delegate == nil)
        return;

    _awaitingDisposition = YES;
    [_session _addDelegateBlock:^{
        [delegate URLSession:_session dataTask:self didReceiveResponse:response completionHandler:^(NSURLSessionResponseDisposition disposition) {
            _NSURLSessionCurlPerform(^{
                [self _applyDisposition:disposition];
            });
        }];
    }];
}

- (void)_applyDisposition:(NSURLSessionResponseDisposition)disposition
{
    if (_finished || !_awaitingDisposition)
        return;
    _awaitingDisposition = NO;

    if (disposition == NSURLSessionResponseAllow)
    {
        if (_transferDoneWhileAwaiting)
        {
            [self _transferDoneWithCode:_doneCode];
        }
        else
        {
            _writePaused = NO;
            [self _updatePause];
        }
        return;
    }

    @synchronized(self)
    {
        _state = NSURLSessionTaskStateCanceling;
    }
    [self _abortTransfer];
    if (disposition == NSURLSessionResponseCancel)
        [self _finishWithError:[self _errorWithCode:NSURLErrorCancelled description:@"cancelled"]];
    else
        [self _finishWithError:[self _errorWithCode:NSURLErrorUnknown description:[NSString stringWithFormat:@"response disposition %ld is not supported yet", (long)disposition]]];
}

- (void)_setBodyObserver:(void (^)(int64_t length, int64_t received, int64_t expected))observer
{
    void (^old)(int64_t, int64_t, int64_t);
    void (^newCopy)(int64_t, int64_t, int64_t) = [observer copy];
    @synchronized(self)
    {
        old = _bodyObserver;
        _bodyObserver = newCopy;
    }
    [old release];
}

- (void)_deliverData:(NSData *)data
{
    int64_t received, expected;
    void (^observer)(int64_t, int64_t, int64_t) = nil;
    @synchronized(self)
    {
        _countOfBytesReceived += [data length];
        received = _countOfBytesReceived;
        expected = _countOfBytesExpectedToReceive;
        observer = [_bodyObserver retain];
    }
    if (observer != nil)
    {
        observer([data length], received, expected);
        [observer release];
    }
    [_cacheBody appendData:data];
    if ([_cacheBody length] > _cacheBodyLimit)
    {
        [_cacheBody release];
        _cacheBody = nil;
    }
    if (_completionHandler != nil)
    {
        if (_receivedData == nil)
            _receivedData = [[NSMutableData alloc] init];
        [_receivedData appendData:data];
        return;
    }
    id delegate = [_session _delegateForTask:self respondingTo:@selector(URLSession:dataTask:didReceiveData:)];
    if (delegate != nil)
    {
        [_session _addDelegateBlock:^{
            [delegate URLSession:_session dataTask:self didReceiveData:data];
        }];
    }
}

- (size_t)_receivedBody:(const char *)bytes length:(size_t)length
{
    if (_redirectResponse != nil)
    {
        [_redirectBody appendBytes:bytes length:length];
        return length;
    }
    if (_awaitingDisposition)
    {
        _writePaused = YES;
        return CURL_WRITEFUNC_PAUSE;
    }
    [self _deliverData:[NSData dataWithBytes:bytes length:length]];
    return length;
}

- (void)_uploadedBytes:(int64_t)uploaded
{
    int64_t sent, expected, delta;
    if (_sendsStream)
        uploaded = _NSURLSessionUploadBodyBytes(&_upload, uploaded);
    @synchronized(self)
    {
        delta = uploaded - _countOfBytesSent;
        if (delta <= 0)
            return;
        _countOfBytesSent = uploaded;
        sent = _countOfBytesSent;
        expected = _countOfBytesExpectedToSend;
    }
    NSURLSessionTask *delegateTask = _downloadTask != nil ? _downloadTask : self;
    id delegate = [_session _delegateForTask:delegateTask respondingTo:@selector(URLSession:task:didSendBodyData:totalBytesSent:totalBytesExpectedToSend:)];
    if (delegate == nil)
        return;
    [_session _addDelegateBlock:^{
        [delegate URLSession:_session task:delegateTask didSendBodyData:delta totalBytesSent:sent totalBytesExpectedToSend:expected];
    }];
}

- (void)_curlTransferDidCompleteWithCode:(CURLcode)code
{
    if (_awaitingDisposition)
    {
        _transferDoneWhileAwaiting = YES;
        _doneCode = code;
        return;
    }
    [self _transferDoneWithCode:code];
}

- (void)_transferDoneWithCode:(CURLcode)code
{
    NSString *message = nil;
    if (code != CURLE_OK)
    {
        const char *text = (_curlErrorBuffer != NULL && _curlErrorBuffer[0] != '\0') ? _curlErrorBuffer : [self _curl]->easy_strerror(code);
        message = [NSString stringWithUTF8String:text];
    }
    // libcurl only knows that the read callback stopped the transfer.
    NSError *bodyError = nil;
    if (code != CURLE_OK && _sendsStream && _upload.failure != _NSURLSessionUploadSucceeding)
    {
        NSError *streamError = _upload.failure == _NSURLSessionUploadReadFailed ? [_bodyStream streamError] : nil;
        NSString *reason = _upload.failure == _NSURLSessionUploadReadFailed ?
            @"the request body stream failed" : @"the request body stream ended before its Content-Length";
        NSMutableDictionary *info = [NSMutableDictionary dictionaryWithDictionary:[[self _errorWithCode:NSURLErrorUnknown description:reason] userInfo]];
        if (streamError != nil)
            [info setObject:streamError forKey:NSUnderlyingErrorKey];
        bodyError = [NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorUnknown userInfo:info];
    }
    long verifyResult = 0;
    if (code == CURLE_PEER_FAILED_VERIFICATION && _easy != NULL)
        [self _curl]->easy_getinfo(_easy, CURLINFO_SSL_VERIFYRESULT, &verifyResult);
    [self _releaseEasy];
    _transferDoneWhileAwaiting = NO;

    if (code == CURLE_OK && _notModifiedResponse != nil)
    {
        [self _deliverRevalidatedResponse];
        return;
    }
    if (bodyError != nil)
    {
        [self _finishWithError:bodyError];
        return;
    }
    if (code != CURLE_OK)
    {
        NSInteger errorCode = _NSURLSessionErrorCodeForCurl(code, verifyResult);
        if (_NSURLSessionTLSIsRefusal(code, _NSURLSessionTLSVersionsOfConfiguration([self _configuration])))
            errorCode = NSURLErrorSecureConnectionFailed;
        [self _finishWithError:[self _errorWithCode:errorCode description:message]];
        return;
    }
    if (_redirectRequest != nil)
    {
        [self _followRedirect];
        return;
    }
    if (_asksAppleIDContext)
    {
        [self _askAppleIDContextAboutResponse];
        return;
    }
    if (_redirectResponse != nil)
    {
        [self _askForCredential];
        return;
    }
    if (_redirectBody != nil)
    {
        // The body of a redirect or challenge the delegate declined, or of a
        // local load.
        NSData *body = [_redirectBody autorelease];
        _redirectBody = nil;
        if ([body length] != 0)
            [self _deliverData:body];
    }
    [self _finishWithError:nil];
}

- (void)_followRedirect
{
    NSURLRequest *request = [_redirectRequest autorelease];
    NSHTTPURLResponse *response = [_redirectResponse autorelease];
    _redirectRequest = nil;
    _redirectResponse = nil;

    if (++_redirectCount > kMaximumRedirects)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorHTTPTooManyRedirects description:@"too many HTTP redirects"]];
        return;
    }

    NSURLSessionTask *delegateTask = _downloadTask != nil ? _downloadTask : self;
    id delegate = [_session _delegateForTask:delegateTask respondingTo:@selector(URLSession:task:willPerformHTTPRedirection:newRequest:completionHandler:)];
    if (delegate == nil)
    {
        [self _redirectDecided:request response:response];
        return;
    }
    [_session _addDelegateBlock:^{
        // Read and set on the transport thread.
        __block BOOL answered = NO;
        [delegate URLSession:_session task:delegateTask willPerformHTTPRedirection:response newRequest:request completionHandler:^(NSURLRequest *chosen) {
            NSURLRequest *copy = [chosen copy];
            _NSURLSessionCurlPerform(^{
                if (!answered)
                {
                    answered = YES;
                    [self _redirectDecided:copy response:response];
                }
            });
            [copy release];
        }];
    }];
}

- (void)_redirectDecided:(NSURLRequest *)request response:(NSHTTPURLResponse *)response
{
    if (_finished)
        return;
    if (request != nil)
    {
        [_redirectBody release];
        _redirectBody = nil;
        [self _startTransferWithRequest:request];
        return;
    }

    // Declined: the redirect response and its body become the result.
    [self _deliverResponse:response];
    if (_awaitingDisposition)
    {
        _transferDoneWhileAwaiting = YES;
        _doneCode = CURLE_OK;
        return;
    }
    [self _transferDoneWithCode:CURLE_OK];
}

// Offers the challenges of the held 401 to the delegate, one at a time.
- (void)_askForCredential
{
    NSHTTPURLResponse *response = [_redirectResponse autorelease];
    _redirectResponse = nil;
    if (_sentCredential)
        _authFailureCount++;

    _NSURLSessionAuthChallenge challenges[8];
    size_t count = _NSURLSessionAuthParse(challengeField(response), challenges, 8);
    NSURL *url = [_currentRequest URL];
    NSString *protocol = [[url scheme] caseInsensitiveCompare:@"https"] == NSOrderedSame ? NSURLProtectionSpaceHTTPS : NSURLProtectionSpaceHTTP;
    NSMutableArray *spaces = [NSMutableArray array];
    for (size_t i = 0; i < count; i++)
    {
        // Bytes above ASCII in a field value are ISO-8859-1 (RFC 7230 3.2.4), and macOS 10.14.4 and 26.7.3 read a
        // realm so also when the server sent UTF-8 (black-box observation). Test: tests/nsurlsession-auth.m
        NSString *realm = [NSString stringWithCString:challenges[i].realm encoding:NSISOLatin1StringEncoding];
        // A challenge without a realm is for the host: Alamofire's test httpBasicAuthenticationWithStoredCredentials,
        // which passes on macOS, stores the credential so.
        if ([realm length] == 0)
            realm = [url host];
        NSURLProtectionSpace *space = [[[NSURLProtectionSpace alloc] initWithHost:[url host] port:effectivePort(url) protocol:protocol realm:realm
            authenticationMethod:challenges[i].method == _NSURLSessionAuthDigest ? NSURLAuthenticationMethodHTTPDigest : NSURLAuthenticationMethodHTTPBasic] autorelease];
        [spaces addObject:space];
    }
    [self _offerChallenge:spaces index:0 response:response];
}

// Sends the request again with the credential, a body stream anew. NO if it cannot be used for the space.
- (BOOL)_answerChallengeOfSpace:(NSURLProtectionSpace *)space credential:(NSURLCredential *)credential response:(NSHTTPURLResponse *)response
{
    _NSURLSessionAuthMethod method = [[space authenticationMethod] isEqualToString:NSURLAuthenticationMethodHTTPDigest] ? _NSURLSessionAuthDigest : _NSURLSessionAuthBasic;
    if (credential == nil || !_NSURLSessionAuthUsable(method, [[credential user] UTF8String], [[credential password] UTF8String]))
        return NO;
    [credential retain];
    [_credential release];
    _credential = credential;
    [_credentialURL release];
    _credentialURL = [[_currentRequest URL] retain];
    _credentialMethod = method;
    [self _redirectDecided:_currentRequest response:response];
    return YES;
}

// What happens without a delegate: the stored credential is tried once.
- (void)_handleChallengeOfSpaces:(NSArray *)spaces index:(NSUInteger)index response:(NSHTTPURLResponse *)response
{
    for (; _authFailureCount == 0 && index < [spaces count]; index++)
    {
        NSURLProtectionSpace *space = [spaces objectAtIndex:index];
        NSURLCredential *stored = [[[self _configuration] URLCredentialStorage] defaultCredentialForProtectionSpace:space];
        if ([self _answerChallengeOfSpace:space credential:stored response:response])
            return;
    }
    // The 401 is the response.
    [self _redirectDecided:nil response:response];
}

- (void)_offerChallenge:(NSArray *)spaces index:(NSUInteger)index response:(NSHTTPURLResponse *)response
{
    NSURLSessionTask *delegateTask = _downloadTask != nil ? _downloadTask : self;
    id delegate = [_session _delegateForTask:delegateTask respondingTo:@selector(URLSession:task:didReceiveChallenge:completionHandler:)];
    if (delegate == nil || index >= [spaces count])
    {
        [self _handleChallengeOfSpaces:spaces index:index response:response];
        return;
    }
    NSURLProtectionSpace *space = [spaces objectAtIndex:index];
    NSURLCredential *proposed = [[[self _configuration] URLCredentialStorage] defaultCredentialForProtectionSpace:space];
    NSURLAuthenticationChallenge *challenge = [[[NSURLAuthenticationChallenge alloc] initWithProtectionSpace:space
        proposedCredential:proposed previousFailureCount:_authFailureCount failureResponse:response error:nil sender:nil] autorelease];
    NSUInteger serial = ++_challengeSerial;
    [self _expireChallenge:serial deadline:_resourceDeadline];
    if (_finished)
        return;
    [_session _addDelegateBlock:^{
        [delegate URLSession:_session task:delegateTask didReceiveChallenge:challenge completionHandler:^(NSURLSessionAuthChallengeDisposition disposition, NSURLCredential *credential) {
            NSURLCredential *chosen = [credential retain];
            _NSURLSessionCurlPerform(^{
                if (serial == _challengeSerial && !_finished)
                {
                    _challengeSerial++;
                    if (disposition == NSURLSessionAuthChallengeCancelAuthenticationChallenge)
                    {
                        [self _finishWithError:[self _errorWithCode:NSURLErrorCancelled description:@"cancelled"]];
                    }
                    else if (disposition == NSURLSessionAuthChallengeRejectProtectionSpace)
                    {
                        [self _offerChallenge:spaces index:index + 1 response:response];
                    }
                    else if (disposition == NSURLSessionAuthChallengePerformDefaultHandling)
                    {
                        [self _handleChallengeOfSpaces:spaces index:index response:response];
                    }
                    else if (![self _answerChallengeOfSpace:space credential:chosen response:response])
                    {
                        [self _redirectDecided:nil response:response];
                    }
                }
                [chosen release];
            });
        }];
    }];
}

// Apple ID context: an object that adds header fields to the requests of a session's tasks, and decides about
// responses whose status it lists. _askForCredential does the same for the task's delegate.
//
// QUIRK: none of this is documented. Evidence: black-box observation on macOS 27.3 with a context of our own
// (tier 2). Test: tests/nsurlsession-apple-id-context.m, which pins that
// - the context is copied by the configuration, its copies and every task, and asked once per session for the status
//   codes; if they are nil it is not asked anything else. The session's context counts even for a task that adopted
//   another configuration;
// - before a request is sent, redirects and answers to a challenge included, it is asked with a nil response. NO
//   cancels the task. With YES its fields replace those of the request, which does not show them;
// - it is asked about a response with a listed status before anything else is done with it: no cookies are stored, no
//   redirect followed and no challenge offered. With NO the response is the task's result, with YES another request
//   is sent instead (see _askAppleIDContextAboutResponse);
// - the request and resource timeouts cover the wait for an answer, also while the task is suspended.
// Not done yet: on macOS, WebSocket tasks ask the context too.
- (void)_askAppleIDContext:(NSHTTPURLResponse *)response answer:(_NSURLSessionAppleIDAnswer)answer
{
    [self _startResourceTimeout];
    CFAbsoluteTime deadline = _resourceDeadline;
    NSTimeInterval idle = [self _idleTimeoutForRequest:_currentRequest];
    if (idle > 0 && (deadline == 0 || CFAbsoluteTimeGetCurrent() + idle < deadline))
        deadline = CFAbsoluteTimeGetCurrent() + idle;
    NSUInteger serial = ++_challengeSerial;
    [self _expireChallenge:serial deadline:deadline];
    if (_finished)
        return;

    NSURLSessionTask *task = _downloadTask != nil ? _downloadTask : self;
    // May be called on any thread; the first call counts.
    _NSURLSessionAppleIDAnswer completion = ^(BOOL proceed, NSDictionary *headers, NSURLRequest *request) {
        NSDictionary *headersCopy = [headers copy];
        NSURLRequest *requestCopy = [request copy];
        _NSURLSessionCurlPerform(^{
            if (serial == _challengeSerial && !_finished)
            {
                _challengeSerial++;
                answer(proceed, headersCopy, requestCopy);
            }
        });
        [headersCopy release];
        [requestCopy release];
    };
    // Not on the transport thread: the context may load something itself before it answers.
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        if ([_appleIDContext respondsToSelector:@selector(URLSession:task:getAppleIDRequestOrHeadersForResponse:completionHandler:)])
        {
            [_appleIDContext URLSession:_session task:task getAppleIDRequestOrHeadersForResponse:response completionHandler:completion];
        }
        else
        {
            [_appleIDContext URLSession:_session task:task getAppleIDHeadersForResponse:response completionHandler:^(BOOL proceed, NSDictionary *headers) {
                completion(proceed, headers, nil);
            }];
        }
        [pool drain];
    });
}

- (void)_askAppleIDContextAboutResponse
{
    NSHTTPURLResponse *response = [_redirectResponse autorelease];
    _redirectResponse = nil;
    _asksAppleIDContext = NO;
    [self _askAppleIDContext:response answer:^(BOOL proceed, NSDictionary *headers, NSURLRequest *request) {
        if (!proceed)
        {
            _NSURLSessionStoreResponseCookies(_NSURLSessionCookieStorageForRequest([self _configuration], _currentRequest), self, response);
            [self _redirectDecided:nil response:response];
            return;
        }
        if (request != nil)
        {
            // Its body, or none, replaces that of an upload task.
            _streamedUploadTask = NO;
            [_taskBody release];
            _taskBody = nil;
        }
        else if (headers != nil)
        {
            [_appleIDHeaders release];
            _appleIDHeaders = [headers retain];
            _appleIDHeadersDecided = YES;
        }
        [self _redirectDecided:request != nil ? request : _currentRequest response:response];
    }];
}

// A deadline also bounds the wait for the delegate or the Apple ID context; 0 is none.
- (void)_expireChallenge:(NSUInteger)serial deadline:(CFAbsoluteTime)deadline
{
    if (_finished || serial != _challengeSerial || deadline == 0)
        return;
    if (CFAbsoluteTimeGetCurrent() >= deadline)
    {
        [self _finishWithError:[self _errorWithCode:NSURLErrorTimedOut description:deadline == _resourceDeadline ? @"The resource timeout expired" : @"The request timed out"]];
        return;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        _NSURLSessionCurlPerform(^{
            [self _expireChallenge:serial deadline:deadline];
        });
    });
}

// May run on any thread when no transfer was ever started.
- (void)_finishWithError:(NSError *)error
{
    if (error != nil && !_finished && [error code] != NSURLErrorCancelled)
        error = errorWithResumeData(error, [self _makeResumeData]);
    @synchronized(self)
    {
        if (_finished)
            return;
        _finished = YES;
        _state = NSURLSessionTaskStateCompleted;
        [_error release];
        _error = [error copy];
    }
    if (_easy != NULL || _protocol != nil)
        [self _abortTransfer];

    NSData *data = nil;
    if (error == nil)
        data = _receivedData != nil ? [[_receivedData copy] autorelease] : [NSData data];
    NSURLResponse *response = [self response];
    __NSCFURLSession *session = _session;
    if (error == nil && _cacheBody != nil)
        [self _storeResponse];
    NSURLSessionTaskMetrics *metrics = _metricsReportedByOwner ? nil : [self _metrics];
    [session _addDelegateBlock:^{
        [self retain];
        if (metrics != nil)
            deliverMetrics(session, self, metrics);
        if (_completionHandler != nil)
        {
            void (^handler)(NSData *data, NSURLResponse *response, NSError *error) = [[_completionHandler retain] autorelease];
            [_completionHandler release];
            _completionHandler = nil;
            handler(data, response, error);
        }
        else
        {
            id delegate = [session _delegateForTask:self respondingTo:@selector(URLSession:task:didCompleteWithError:)];
            [delegate URLSession:session task:self didCompleteWithError:error];
        }
        [self setDelegate:nil];
        [session _taskDidFinish:self];
        [self autorelease];
    }];
}

- (NSURLSessionTaskMetrics *)_incompleteTaskMetrics
{
    return [self _metrics];
}

- (NSURLSessionTaskMetrics *)_metrics
{
    CFAbsoluteTime start, end = CFAbsoluteTimeGetCurrent();
    NSUInteger redirects;
    @synchronized(self)
    {
        start = _started ? _startTime : end;
        redirects = _redirectCount;
    }
    NSDateInterval *interval = [[[NSDateInterval alloc] initWithStartDate:[NSDate dateWithTimeIntervalSinceReferenceDate:start]
                                                                   endDate:[NSDate dateWithTimeIntervalSinceReferenceDate:end]] autorelease];
    return [[[NSURLSessionTaskMetrics alloc] _initWithTaskInterval:interval redirectCount:redirects] autorelease];
}

- (void)_setMetricsReportedByOwner
{
    _metricsReportedByOwner = YES;
}

- (void)_setDownloadTask:(NSURLSessionTask *)task
{
    _downloadTask = task;
}

- (void)_setStreamedUploadTask
{
    _streamedUploadTask = YES;
    _isUploadTask = YES;
}

- (BOOL)_isUploadTask
{
    return _isUploadTask;
}

- (void)_setTaskBody:(NSData *)body error:(NSError *)error
{
    _isUploadTask = YES;
    _taskBody = [body copy];
    _taskBodyError = [error retain];
    _countOfBytesExpectedToSend = [_taskBody length];
}

@end

@implementation __NSCFURLSessionDownloadTask

- (id)_initWithSession:(__NSCFURLSession *)session request:(NSURLRequest *)request identifier:(NSUInteger)identifier completionHandler:(DownloadTaskCompletionHandler)completionHandler
{
    self = [super init];
    if (self) {
        _session = session;
        _originalRequest = [request copy];
        _currentRequest = [request copy];
        _taskIdentifier = identifier;
        _completionHandler = [completionHandler copy];
        _state = NSURLSessionTaskStateSuspended;
        _priority = NSURLSessionTaskPriorityDefault;
        _settings = [[_NSURLSessionTaskSettings alloc] init];

        [self retain];
        _innerTask = [[__NSCFURLSessionDataTask alloc] _initWithSession:session request:request identifier:identifier completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            [self _handleInnerCompletionWithData:data response:response error:error];
            [self autorelease];
        }];
        [(__NSCFURLSessionDataTask *)_innerTask _setMetricsReportedByOwner];
        [(__NSCFURLSessionDataTask *)_innerTask _setDownloadTask:self];
        /* The delegate hears how far the download is; at most ten times a second, and
           always the last piece. */
        if (_completionHandler == nil) {
            __block int64_t written = 0;
            __block CFAbsoluteTime reportedAt = 0;
            [(__NSCFURLSessionDataTask *)_innerTask _setBodyObserver:^(int64_t length, int64_t received, int64_t expected) {
                written += length;
                CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
                if (received != expected && now - reportedAt < 0.1)
                    return;
                id delegate = [session _delegateForTask:self respondingTo:@selector(URLSession:downloadTask:didWriteData:totalBytesWritten:totalBytesExpectedToWrite:)];
                if (delegate == nil)
                    return;
                int64_t piece = written;
                written = 0;
                reportedAt = now;
                [session _addDelegateBlock:^{
                    [delegate URLSession:session downloadTask:self didWriteData:piece totalBytesWritten:received
                        totalBytesExpectedToWrite:expected >= 0 ? expected : NSURLSessionTransferSizeUnknown];
                }];
            }];
        }
    }
    return self;
}

- (void)_handleInnerCompletionWithData:(NSData *)data response:(NSURLResponse *)response error:(NSError *)error
{
    /* It holds this task: let go of it. */
    [(__NSCFURLSessionDataTask *)_innerTask _setBodyObserver:nil];
    _response = [response retain];
    _error = [error retain];
    _state = NSURLSessionTaskStateCompleted;

    NSURL *tempURL = nil;
    if (error == nil && data != nil) {
        NSString *guid = [[NSProcessInfo processInfo] globallyUniqueString];
        NSString *tempDir = NSTemporaryDirectory();
        if (tempDir == nil)
            tempDir = @"/tmp";
        NSString *tempPath = [tempDir stringByAppendingPathComponent:guid];
        if ([data writeToFile:tempPath atomically:YES]) {
            tempURL = [NSURL fileURLWithPath:tempPath];
        }
    }

    __NSCFURLSession *session = _session;
    deliverMetrics(session, self, [(__NSCFURLSessionDataTask *)_innerTask _metrics]);
    if (_completionHandler != nil) {
        DownloadTaskCompletionHandler handler = [[_completionHandler retain] autorelease];
        [_completionHandler release];
        _completionHandler = nil;
        handler(tempURL, response, error);
    } else {
        if (tempURL != nil) {
            id downloadDelegate = [session _delegateForTask:self respondingTo:@selector(URLSession:downloadTask:didFinishDownloadingToURL:)];
            if (downloadDelegate) {
                [downloadDelegate URLSession:session downloadTask:self didFinishDownloadingToURL:tempURL];
            }
        }
        id taskDelegate = [session _delegateForTask:self respondingTo:@selector(URLSession:task:didCompleteWithError:)];
        if (taskDelegate) {
            [taskDelegate URLSession:session task:self didCompleteWithError:error];
        }
    }
    [self setDelegate:nil];
    [session _taskDidFinish:self];
}

- (void)resume {
    _state = NSURLSessionTaskStateRunning;
    [_innerTask resume];
}

- (void)suspend {
    _state = NSURLSessionTaskStateSuspended;
    [_innerTask suspend];
}

- (void)cancel {
    _state = NSURLSessionTaskStateCanceling;
    [_innerTask cancel];
}

- (void)cancelByProducingResumeData:(void (^)(NSData *resumeData))completionHandler {
    [(__NSCFURLSessionDataTask *)_innerTask _cancelProducingResumeData:completionHandler];
}

- (void)_setResumeState:(NSDictionary *)state data:(NSData *)data {
    [(__NSCFURLSessionDataTask *)_innerTask _setResumeState:state data:data];
}

- (NSError *)error {
    return [_innerTask error];
}

- (NSURLSessionTaskState)state {
    return _innerTask ? [_innerTask state] : _state;
}

- (NSURLResponse *)response {
    return _innerTask ? [_innerTask response] : _response;
}

- (NSURLRequest *)originalRequest {
    return _originalRequest;
}

- (NSURLRequest *)currentRequest {
    return _innerTask ? [_innerTask currentRequest] : _currentRequest;
}

- (NSUInteger)taskIdentifier {
    return _taskIdentifier;
}

- (NSString *)taskDescription {
    return _taskDescription;
}

- (void)setTaskDescription:(NSString *)desc {
    [_taskDescription release];
    _taskDescription = [desc copy];
}

- (float)priority {
    return _priority;
}

- (void)setPriority:(float)priority {
    if (acceptsTaskPriority(priority))
        _priority = priority;
}

- (id <NSURLSessionTaskDelegate>)delegate {
    @synchronized(self) {
        return [[_delegate retain] autorelease];
    }
}

- (void)setDelegate:(id <NSURLSessionTaskDelegate>)delegate {
    id old;
    [delegate retain];
    @synchronized(self) {
        old = _delegate;
        _delegate = delegate;
    }
    [old release];
}

- (int64_t)countOfBytesReceived {
    return _innerTask ? [_innerTask countOfBytesReceived] : _countOfBytesReceived;
}

- (int64_t)countOfBytesSent {
    return [_innerTask countOfBytesSent];
}

- (int64_t)countOfBytesExpectedToSend {
    return [_innerTask countOfBytesExpectedToSend];
}

- (int64_t)countOfBytesExpectedToReceive {
    return _innerTask ? [_innerTask countOfBytesExpectedToReceive] : _countOfBytesExpectedToReceive;
}

- (void)dealloc {
    [_originalRequest release];
    [_currentRequest release];
    [_response release];
    [_error release];
    [_innerTask release];
    [_completionHandler release];
    [_taskDescription release];
    [_delegate release];
    [_settings release];
    [super dealloc];
}

- (_NSURLSessionTaskSettings *)_settings
{
    return _settings;
}

- (NSURLRequest *)_protocolRequest
{
    return [_innerTask _protocolRequest];
}

- (NSURLSessionTaskMetrics *)_incompleteTaskMetrics
{
    return [(__NSCFURLSessionDataTask *)_innerTask _metrics];
}

@end
