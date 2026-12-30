// Copyright (C) 2026 Lubos Dolezel
// Guest test: sessions use their configuration's NSURLCache as its cache policies and HTTP's rules say, and a download
// that was cancelled or cut goes on where it stopped. Needs urlsession-test-server.py; argument: its URL. No ARC.
#import <Foundation/Foundation.h>
#include <stdio.h>

static int failures;
#define CHECK(ok, ...) do { BOOL good = (ok); printf("%s: line %d %s", good ? "PASS" : "FAIL", __LINE__, #ok); if (!good) { failures++; printf(" | " __VA_ARGS__); } puts(""); } while (0)

static NSString *base;
static BOOL finished(dispatch_semaphore_t s) { return dispatch_semaphore_wait(s, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC)) == 0; }

static NSMutableURLRequest *get(NSString *path)
{
    return [NSMutableURLRequest requestWithURL:[NSURL URLWithString:[base stringByAppendingString:path]]];
}

// "status body", or the error's code
static NSString *load(NSURLSession *session, NSURLRequest *request)
{
    __block NSString *result = nil;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [[session dataTaskWithRequest:request completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        NSString *text = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
        if ([text length] > 8) text = [NSString stringWithFormat:@"%lu bytes", (unsigned long)[text length]];
        result = error ? [[NSString alloc] initWithFormat:@"error %ld", (long)[error code]] :
            [[NSString alloc] initWithFormat:@"%ld %@", (long)[(NSHTTPURLResponse *)response statusCode], text];
        dispatch_semaphore_signal(done);
    }] resume];
    finished(done);
    return result;
}

static NSString *loadWithPolicy(NSURLSession *session, NSString *path, NSURLRequestCachePolicy policy)
{
    NSMutableURLRequest *request = get(path);
    [request setCachePolicy:policy];
    return load(session, request);
}

@interface Delegate : NSObject <NSURLSessionDataDelegate, NSURLSessionDownloadDelegate> {
@public
    NSMutableString *events;
    dispatch_semaphore_t done;
    BOOL refuses;
    int64_t cancelAt, written, total, lastTotal;
    NSData *resumeData, *file;
    NSError *failure;
}
@end
@implementation Delegate
- (id)init { if ((self = [super init])) { events = [NSMutableString new]; done = dispatch_semaphore_create(0); } return self; }
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)d { [events appendString:@"data "]; }
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t willCacheResponse:(NSCachedURLResponse *)r completionHandler:(void (^)(NSCachedURLResponse *))h
{
    [events appendString:@"cache "];
    h(refuses ? nil : r);
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didFinishCollectingMetrics:(id)m { [events appendString:@"metrics "]; }
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)e
{
    [events appendFormat:@"complete%ld", (long)[e code]];
    failure = [e retain];
    dispatch_semaphore_signal(done);
}
- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didWriteData:(int64_t)w totalBytesWritten:(int64_t)all totalBytesExpectedToWrite:(int64_t)e
{
    written += w;
    lastTotal = all;
    total = e;
    if (cancelAt != 0 && all >= cancelAt)
    {
        cancelAt = 0;
        [t cancelByProducingResumeData:^(NSData *data) { resumeData = [data copy]; [events appendString:data ? @"resume " : @"none "]; }];
    }
}
- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didResumeAtOffset:(int64_t)o expectedTotalBytes:(int64_t)e
{
    [events appendString:o != 0 ? @"resumed " : @"restarted "];
    total = e;
    if (o != 0) written = o;
}
- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didFinishDownloadingToURL:(NSURL *)u
{
    file = [[NSData alloc] initWithContentsOfURL:u];
    [events appendString:@"file "];
}
@end

static NSData *expected(NSUInteger size)
{
    NSMutableData *data = [NSMutableData dataWithLength:size];
    for (NSUInteger i = 0; i < size; i++) ((uint8_t *)[data mutableBytes])[i] = (i * 7 + i / 251) % 256;
    return data;
}

static Delegate *run(NSURLSession *(^session)(Delegate *), NSURLSessionTask *(^task)(NSURLSession *), int64_t cancelAt)
{
    Delegate *delegate = [Delegate new];
    delegate->cancelAt = cancelAt;
    [task(session(delegate)) resume];
    finished(delegate->done);
    return delegate;
}

int main(int argc, char **argv)
{
    if (argc < 2) { puts("usage: nsurlsession-cache-resume <server URL>"); return 2; }
    @autoreleasepool {
        base = [[NSString alloc] initWithUTF8String:argv[1]];
        NSString *run_ = [NSString stringWithFormat:@"&run=%@", [[NSProcessInfo processInfo] globallyUniqueString]];
        NSString *(^path)(NSString *) = ^(NSString *query) { return [NSString stringWithFormat:@"/cache?%@%@", query, run_]; };

        NSURLSessionConfiguration *configuration = [NSURLSessionConfiguration defaultSessionConfiguration];
        [configuration setURLCache:[[NSURLCache alloc] initWithMemoryCapacity:1 << 20 diskCapacity:1 << 20 diskPath:nil]];
        NSURLSession *session = [NSURLSession sessionWithConfiguration:configuration];
        NSString *fresh = path(@"Cache-Control=max-age%3D60"), *old = path(@"Cache-Control=max-age%3D0"), *never = path(@"Cache-Control=no-store");
        CHECK([load(session, get(fresh)) isEqual:@"200 1"]);
        CHECK([load(session, get(fresh)) isEqual:@"200 1"]);
        CHECK([loadWithPolicy(session, fresh, NSURLRequestReloadIgnoringLocalCacheData) isEqual:@"200 2"]);
        CHECK([load(session, get(fresh)) isEqual:@"200 2"]);
        CHECK([load(session, get(old)) isEqual:@"200 1"]);
        CHECK([load(session, get(old)) isEqual:@"200 2"]);
        CHECK([loadWithPolicy(session, old, NSURLRequestReturnCacheDataElseLoad) isEqual:@"200 2"]);
        CHECK([loadWithPolicy(session, old, NSURLRequestReturnCacheDataDontLoad) isEqual:@"200 2"]);
        CHECK([load(session, get(never)) isEqual:@"200 1"]);
        CHECK([loadWithPolicy(session, never, NSURLRequestReturnCacheDataElseLoad) isEqual:@"200 2"]);
        CHECK([loadWithPolicy(session, never, NSURLRequestReturnCacheDataDontLoad) isEqual:@"error -1008"]);

        // The server is asked about an old response and says that it still holds.
        NSString *tagged = path(@"Cache-Control=no-cache&ETag=%22a%22"), *dated = path(@"Cache-Control=no-cache&Last-Modified=Tue,%2001%20Dec%202026%2000:00:00%20GMT");
        CHECK([load(session, get(tagged)) isEqual:@"200 1"] && [load(session, get(tagged)) isEqual:@"200 1"]);
        CHECK([[(NSHTTPURLResponse *)[[[configuration URLCache] cachedResponseForRequest:get(tagged)] response] valueForHTTPHeaderField:@"X-Count"] isEqual:@"2"]);
        CHECK([load(session, get(dated)) isEqual:@"200 1"] && [load(session, get(dated)) isEqual:@"200 1"]);
        // An application's own conditional request gets the 304.
        NSMutableURLRequest *own = get(tagged);
        [own setValue:@"\"a\"" forHTTPHeaderField:@"If-None-Match"];
        CHECK([load(session, own) isEqual:@"304 "]);

        NSString *varies = path(@"Cache-Control=max-age%3D60&Vary=Accept-Language"), *encoded = path(@"Cache-Control=max-age%3D60&Vary=Accept-Encoding");
        CHECK([load(session, get(varies)) isEqual:@"200 1"] && [load(session, get(varies)) isEqual:@"200 2"]);
        CHECK([load(session, get(encoded)) isEqual:@"200 1"] && [load(session, get(encoded)) isEqual:@"200 1"]);
        NSString *missing = path(@"Cache-Control=max-age%3D60&status=404"), *large = path(@"Cache-Control=max-age%3D60&pad=60000");
        CHECK([load(session, get(missing)) isEqual:@"404 1"] && [load(session, get(missing)) isEqual:@"404 2"]);
        load(session, get(large));
        CHECK([[configuration URLCache] cachedResponseForRequest:get(large)] == nil);
        NSMutableURLRequest *authorized = get(path(@"Cache-Control=max-age%3D60&who=me"));
        [authorized setValue:@"Bearer x" forHTTPHeaderField:@"Authorization"];
        CHECK([load(session, authorized) isEqual:@"200 1"] && [load(session, authorized) isEqual:@"200 2"]);

        NSURLSession *(^delegated)(Delegate *) = ^(Delegate *delegate) { return [NSURLSession sessionWithConfiguration:configuration delegate:delegate delegateQueue:nil]; };
        NSString *asked = path(@"Cache-Control=max-age%3D60&asked=1");
        Delegate *d = [Delegate new];
        d->refuses = YES;
        [[delegated(d) dataTaskWithRequest:get(asked)] resume];
        finished(d->done);
        CHECK([d->events isEqual:@"data cache metrics complete0"], "%s", [d->events UTF8String]);
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s dataTaskWithRequest:get(asked)]; }, 0);
        CHECK([d->events isEqual:@"data cache metrics complete0"], "%s", [d->events UTF8String]);
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s dataTaskWithRequest:get(asked)]; }, 0);
        CHECK([d->events isEqual:@"data metrics complete0"], "%s", [d->events UTF8String]);
        CHECK([load(session, get(asked)) isEqual:@"200 2"]);

        // Downloads
        const NSUInteger size = 400000;
        NSURLSessionTask *(^download)(NSURLSession *) = ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithRequest:get(@"/range?size=400000")]; };
        d = run(delegated, download, 100000);
        CHECK([d->events isEqual:@"resume metrics complete-999"], "%s", [d->events UTF8String]);
        CHECK(d->resumeData != nil && [[[d->failure userInfo] objectForKey:NSURLSessionDownloadTaskResumeData] isEqual:d->resumeData]);
        NSData *resumeData = d->resumeData;
        NSURLSessionTask *(^resume)(NSURLSession *) = ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithResumeData:resumeData]; };
        __block NSURLSessionTask *resumed = nil;
        d = run(delegated, ^(NSURLSession *s) { return resumed = [resume(s) retain]; }, 0);
        CHECK([d->events isEqual:@"resumed file metrics complete0"] || [d->events isEqual:@"resumed metrics file complete0"], "%s", [d->events UTF8String]);
        CHECK([d->file isEqual:expected(size)], "%lu bytes", (unsigned long)[d->file length]);
        CHECK(d->written == size && d->lastTotal == size && d->total == size, "%lld %lld %lld", d->written, d->lastTotal, d->total);
        CHECK([(NSHTTPURLResponse *)[resumed response] statusCode] == 206 && [resumed error] == nil);
        CHECK([[[[resumed originalRequest] URL] path] isEqual:@"/range"] && [[resumed currentRequest] valueForHTTPHeaderField:@"Range"] == nil);
        CHECK([resumed countOfBytesReceived] == size && [resumed countOfBytesExpectedToReceive] == size && [resumed countOfBytesSent] == 0);

        // A connection that breaks leaves the data too.
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithRequest:get(@"/range?size=400000&cut=80000")]; }, 0);
        NSData *cut = [[d->failure userInfo] objectForKey:NSURLSessionDownloadTaskResumeData];
        CHECK([d->events isEqual:@"metrics complete-1005"] && cut != nil, "%s", [d->events UTF8String]);
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithResumeData:cut]; }, 0);
        CHECK([d->file isEqual:expected(size)], "%s %lu bytes", [d->events UTF8String], (unsigned long)[d->file length]);

        // Without -resume the data stays what it was.
        d = [Delegate new];
        NSURLSessionDownloadTask *idle = [delegated(d) downloadTaskWithResumeData:resumeData];
        dispatch_semaphore_t handled = dispatch_semaphore_create(0);
        __block BOOL same = NO;
        [idle cancelByProducingResumeData:^(NSData *data) { same = [data isEqual:resumeData]; dispatch_semaphore_signal(handled); }];
        CHECK(finished(handled) && same);

        load(session, get(@"/range-change"));
        d = run(delegated, resume, 0);
        CHECK([d->events hasPrefix:@"restarted "] && [d->file isEqual:expected(size)], "%s", [d->events UTF8String]);
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithRequest:get(@"/range?size=400000&plain=1")]; }, 100000);
        CHECK([d->events isEqual:@"none metrics complete-999"], "%s", [d->events UTF8String]);
        d = run(delegated, ^(NSURLSession *s) { return (NSURLSessionTask *)[s downloadTaskWithResumeData:[@"no" dataUsingEncoding:NSUTF8StringEncoding]]; }, 0);
        CHECK([d->failure code] == NSURLErrorUnsupportedURL && d->file == nil);

        // Each task in its own list, once.
        NSArray *tasks = @[ [session dataTaskWithRequest:get(@"/text")], [session uploadTaskWithRequest:get(@"/echo") fromData:[NSData data]],
            [session downloadTaskWithRequest:get(@"/text")] ];
        dispatch_semaphore_t listed = dispatch_semaphore_create(0);
        __block BOOL right = NO;
        [session getTasksWithCompletionHandler:^(NSArray *data, NSArray *uploads, NSArray *downloads) {
            right = [data isEqual:@[ tasks[0] ]] && [uploads isEqual:@[ tasks[1] ]] && [downloads isEqual:@[ tasks[2] ]];
            dispatch_semaphore_signal(listed);
        }];
        CHECK(finished(listed) && right);
    }
    puts(failures ? "FAILED" : "ALL PASSED");
    return failures ? 1 : 0;
}
