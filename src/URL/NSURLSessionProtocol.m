//
//  NSURLSessionProtocol.m
//  CFNetwork
//
//  NSURLProtocol subclasses for NSURLSession: the thread they run on and the client they talk to.
//

#import "NSURLSessionProtocol.h"
#import "NSCFURLSession.h"
#import "NSURLSessionCurl.h"
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSData.h>
#import <Foundation/NSURLCache.h>
#include <CoreFoundation/CFRunLoop.h>
#include <dispatch/dispatch.h>
#include <pthread.h>

static CFRunLoopRef protocolRunLoop;

static void ignore(void *info)
{
}

static void *protocolThread(void *started)
{
    pthread_setname_np("org.darlinghq.CFNetwork.CustomProtocols");
    protocolRunLoop = CFRunLoopGetCurrent();
    CFRetain(protocolRunLoop);
    // A run loop without a source returns at once.
    CFRunLoopSourceContext context = { .perform = ignore };
    CFRunLoopSourceRef source = CFRunLoopSourceCreate(NULL, 0, &context);
    CFRunLoopAddSource(protocolRunLoop, source, kCFRunLoopDefaultMode);
    CFRelease(source);
    dispatch_semaphore_signal((dispatch_semaphore_t)started);
    for (;;)
    {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1e10, true);
        [pool drain];
    }
    return NULL;
}

void _NSURLSessionProtocolPerform(void (^block)(void))
{
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        dispatch_semaphore_t started = dispatch_semaphore_create(0);
        pthread_t thread;
        pthread_attr_t attributes;
        pthread_attr_init(&attributes);
        pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&thread, &attributes, protocolThread, started) == 0)
            dispatch_semaphore_wait(started, DISPATCH_TIME_FOREVER);
        pthread_attr_destroy(&attributes);
        dispatch_release(started);
    });
    CFRunLoopPerformBlock(protocolRunLoop, kCFRunLoopDefaultMode, block);
    CFRunLoopWakeUp(protocolRunLoop);
}

@implementation _NSURLSessionProtocolClient

- (id)initWithTask:(__NSCFURLSessionDataTask *)task
{
    self = [super init];
    if (self)
        _task = task;
    return self;
}

- (void)_detach
{
    _task = nil;
}

- (void)_tellTask:(void (^)(__NSCFURLSessionDataTask *task))block
{
    _NSURLSessionCurlPerform(^{
        __NSCFURLSessionDataTask *task = [[_task retain] autorelease];
        [task _protocolEvent:^{
            block(task);
        }];
    });
}

- (void)URLProtocol:(NSURLProtocol *)protocol wasRedirectedToRequest:(NSURLRequest *)request redirectResponse:(NSURLResponse *)redirectResponse
{
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _protocolRedirectedToRequest:request response:redirectResponse];
    }];
}

- (void)URLProtocol:(NSURLProtocol *)protocol cachedResponseIsValid:(NSCachedURLResponse *)cachedResponse
{
    [self URLProtocol:protocol didReceiveResponse:[cachedResponse response] cacheStoragePolicy:[cachedResponse storagePolicy]];
    if ([[cachedResponse data] length] != 0)
        [self URLProtocol:protocol didLoadData:[cachedResponse data]];
}

- (void)URLProtocol:(NSURLProtocol *)protocol didReceiveResponse:(NSURLResponse *)response cacheStoragePolicy:(NSURLCacheStoragePolicy)policy
{
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _deliverResponse:response];
    }];
}

- (void)URLProtocol:(NSURLProtocol *)protocol didLoadData:(NSData *)data
{
    NSData *copy = [data copy];
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _deliverData:copy];
    }];
    [copy release];
}

- (void)URLProtocolDidFinishLoading:(NSURLProtocol *)protocol
{
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _finishWithError:nil];
    }];
}

- (void)URLProtocol:(NSURLProtocol *)protocol didFailWithError:(NSError *)error
{
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _finishWithError:error];
    }];
}

- (void)URLProtocol:(NSURLProtocol *)protocol didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge
{
    [self _tellTask:^(__NSCFURLSessionDataTask *task) {
        [task _protocolReceivedChallenge:challenge];
    }];
}

- (void)URLProtocol:(NSURLProtocol *)protocol didCancelAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge
{
}

@end
