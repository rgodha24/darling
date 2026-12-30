// Copyright (C) 2026 Lubos Dolezel
//
// Guest test: NSURLProtocol subclasses load the requests of an NSURLSession: those of its configuration, and for the
// shared session the registered ones. Data, upload and download tasks, delegate events, redirects, errors, cancelling,
// a time-out, and the request that the protocol sees.
//
// Build: clang -fobjc-arc -framework Foundation nsurlsession-protocol-classes.m
#import <Foundation/Foundation.h>
#include <stdio.h>

static int failures;
#define CHECK(c, ...) do { BOOL ok_ = (c); if (!ok_) { fprintf(stderr, "FAIL line %d: %s ", __LINE__, #c); fprintf(stderr, "" __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static NSInteger started, stopped;

@interface Mock : NSURLProtocol
@end
@implementation Mock
+ (BOOL)canInitWithRequest:(NSURLRequest *)request { return [request.URL.host hasSuffix:@".mock"]; }
+ (NSURLRequest *)canonicalRequestForRequest:(NSURLRequest *)request { return request; }
- (void)startLoading {
    started++;
    NSString *path = self.request.URL.path;
    id<NSURLProtocolClient> client = self.client;
    if ([path isEqual:@"/hang"])
        return;
    if ([path isEqual:@"/fail"]) {
        [client URLProtocol:self didFailWithError:[NSError errorWithDomain:@"Mock" code:7 userInfo:nil]];
        return;
    }
    if ([path isEqual:@"/redirect"]) {
        NSURL *target = [NSURL URLWithString:@"http://b.mock/target"];
        NSHTTPURLResponse *response = [[NSHTTPURLResponse alloc] initWithURL:self.request.URL statusCode:302 HTTPVersion:@"HTTP/1.1" headerFields:@{ @"Location": target.absoluteString }];
        [client URLProtocol:self wasRedirectedToRequest:[NSURLRequest requestWithURL:target] redirectResponse:response];
        [client URLProtocol:self didFailWithError:[NSError errorWithDomain:NSCocoaErrorDomain code:NSUserCancelledError userInfo:nil]];
        return;
    }
    NSMutableData *body = [NSMutableData dataWithData:[path dataUsingEncoding:NSUTF8StringEncoding]];
    NSInputStream *stream = self.request.HTTPBodyStream;
    CHECK(self.request.HTTPBody == nil);
    if (stream) {
        uint8_t buffer[64];
        NSInteger n;
        [stream open];
        while ((n = [stream read:buffer maxLength:sizeof buffer]) > 0)
            [body appendBytes:buffer length:n];
        [stream close];
    }
    NSHTTPURLResponse *response = [[NSHTTPURLResponse alloc] initWithURL:self.request.URL statusCode:201 HTTPVersion:@"HTTP/1.1"
        headerFields:@{ @"X-Extra": [self.request valueForHTTPHeaderField:@"X-Extra"] ?: @"none", @"Content-Length": @(body.length).stringValue }];
    [client URLProtocol:self didReceiveResponse:response cacheStoragePolicy:NSURLCacheStorageNotAllowed];
    [client URLProtocol:self didLoadData:[body subdataWithRange:NSMakeRange(0, 2)]];
    // A run loop is there for timers.
    [NSTimer scheduledTimerWithTimeInterval:0.05 repeats:NO block:^(NSTimer *timer) {
        [client URLProtocol:self didLoadData:[body subdataWithRange:NSMakeRange(2, body.length - 2)]];
        [client URLProtocolDidFinishLoading:self];
    }];
}
- (void)stopLoading { stopped++; }
@end

@interface TaskMock : Mock
@end
@implementation TaskMock
+ (BOOL)canInitWithTask:(NSURLSessionTask *)task { return [task.originalRequest.URL.host isEqual:@"task.host"]; }
- (void)startLoading { CHECK(self.task != nil); [super startLoading]; }
@end

@interface Delegate : NSObject <NSURLSessionDataDelegate, NSURLSessionDownloadDelegate>
@property NSMutableString *events;
@property NSMutableData *data;
@property BOOL refuse;
@property dispatch_semaphore_t done;
@end
@implementation Delegate
- (instancetype)init { self = [super init]; _events = [NSMutableString new]; _data = [NSMutableData new]; _done = dispatch_semaphore_create(0); return self; }
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveResponse:(NSURLResponse *)r completionHandler:(void (^)(NSURLSessionResponseDisposition))handler {
    [_events appendFormat:@"response%ld ", (long)((NSHTTPURLResponse *)r).statusCode];
    // The events after it wait for the answer.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 5), dispatch_get_global_queue(0, 0), ^{ handler(NSURLSessionResponseAllow); });
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)d { [_events appendString:@"data "]; [_data appendData:d]; }
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t willPerformHTTPRedirection:(NSHTTPURLResponse *)r newRequest:(NSURLRequest *)q completionHandler:(void (^)(NSURLRequest *))handler {
    [_events appendString:@"redirect "];
    handler(_refuse ? nil : q);
}
- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didFinishDownloadingToURL:(NSURL *)u { [_events appendString:@"file "]; [_data appendData:[NSData dataWithContentsOfURL:u]]; }
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)e {
    [_events appendFormat:@"complete%ld", (long)e.code];
    dispatch_semaphore_signal(_done);
}
@end

static NSString *text(NSData *data) { return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]; }

static void load(NSURLSession *session, NSURLRequest *request, NSData *__strong *data, NSHTTPURLResponse *__strong *response, NSError *__strong *error) {
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [[session dataTaskWithRequest:request completionHandler:^(NSData *d, NSURLResponse *r, NSError *e) {
        *data = d; *response = (NSHTTPURLResponse *)r; *error = e;
        dispatch_semaphore_signal(done);
    }] resume];
    CHECK(dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC)) == 0);
}

static NSURLRequest *get(NSString *url) { return [NSURLRequest requestWithURL:[NSURL URLWithString:url]]; }

int main(void) {
    @autoreleasepool {
        NSURLSessionConfiguration *configuration = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        CHECK(configuration.protocolClasses != nil);
        configuration.protocolClasses = [@[ Mock.class, TaskMock.class ] arrayByAddingObjectsFromArray:configuration.protocolClasses];
        configuration.HTTPAdditionalHeaders = @{ @"X-Extra": @"yes" };
        NSURLSession *session = [NSURLSession sessionWithConfiguration:configuration];
        NSData *data; NSHTTPURLResponse *response; NSError *error;

        load(session, get(@"https://a.mock/one"), &data, &response, &error);
        CHECK([text(data) isEqual:@"/one"] && response.statusCode == 201 && error == nil);
        CHECK([response.allHeaderFields[@"X-Extra"] isEqual:@"yes"]);

        NSMutableURLRequest *post = [get(@"https://a.mock/post:") mutableCopy];
        post.HTTPMethod = @"POST";
        post.HTTPBody = [@"body" dataUsingEncoding:NSUTF8StringEncoding];
        load(session, post, &data, &response, &error);
        CHECK([text(data) isEqual:@"/post:body"], "%s", text(data).UTF8String);

        load(session, get(@"custom://task.host/task"), &data, &response, &error);
        CHECK([text(data) isEqual:@"/task"], "%s", error.description.UTF8String);

        load(session, get(@"https://a.mock/fail"), &data, &response, &error);
        CHECK([error.domain isEqual:@"Mock"] && error.code == 7 && data == nil);

        load(session, get(@"http://a.mock/redirect"), &data, &response, &error);
        CHECK([text(data) isEqual:@"/target"] && [response.URL.host isEqual:@"b.mock"]);

        NSMutableURLRequest *slow = [get(@"http://a.mock/hang") mutableCopy];
        slow.timeoutInterval = 1;
        load(session, slow, &data, &response, &error);
        CHECK([error.domain isEqual:NSURLErrorDomain] && error.code == NSURLErrorTimedOut);

        // Nothing takes this one: the session itself does.
        load(session, get(@"unknown://host/x"), &data, &response, &error);
        CHECK(error.code == NSURLErrorUnsupportedURL);

        NSURLSessionDataTask *hang = [session dataTaskWithRequest:get(@"http://a.mock/hang")];
        NSInteger before = stopped;
        [hang resume];
        usleep(300000);
        [hang cancel];
        for (int i = 0; i < 100 && (stopped == before || hang.state != NSURLSessionTaskStateCompleted); i++) usleep(20000);
        CHECK(stopped == before + 1 && hang.error.code == NSURLErrorCancelled);

        Delegate *delegate = [Delegate new];
        NSURLSession *delegated = [NSURLSession sessionWithConfiguration:configuration delegate:delegate delegateQueue:nil];
        [[delegated dataTaskWithRequest:get(@"http://a.mock/events")] resume];
        dispatch_semaphore_wait(delegate.done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
        CHECK([delegate.events isEqual:@"response201 data data complete0"], "%s", delegate.events.UTF8String);
        CHECK([text(delegate.data) isEqual:@"/events"]);

        delegate.events = [NSMutableString new]; delegate.data = [NSMutableData new];
        [[delegated downloadTaskWithRequest:get(@"http://a.mock/download")] resume];
        dispatch_semaphore_wait(delegate.done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
        CHECK([delegate.events isEqual:@"file complete0"], "%s", delegate.events.UTF8String);
        CHECK([text(delegate.data) isEqual:@"/download"]);

        delegate.events = [NSMutableString new]; delegate.refuse = YES;
        [[delegated dataTaskWithRequest:get(@"http://a.mock/redirect")] resume];
        dispatch_semaphore_wait(delegate.done, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
        CHECK([delegate.events isEqual:@"redirect response302 complete0"], "%s", delegate.events.UTF8String);

        // Registered classes are for the shared session.
        CHECK([NSURLProtocol registerClass:Mock.class]);
        load(NSURLSession.sharedSession, get(@"https://a.mock/shared"), &data, &response, &error);
        CHECK([text(data) isEqual:@"/shared"]);
        [NSURLProtocol unregisterClass:Mock.class];

        for (int i = 0; i < 100 && stopped != started; i++) usleep(20000);
        CHECK(stopped == started, "%ld %ld", (long)started, (long)stopped);
    }
    puts(failures ? "FAIL" : "PASS");
    return failures != 0;
}
