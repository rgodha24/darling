#import <Foundation/NSURLProtocol.h>

@class __NSCFURLSessionDataTask;

// Runs block on the thread of the NSURLProtocol subclasses, which has a run loop in the default mode. One thread serves
// all of them, as on macOS: a subclass is started, stopped and asked about requests there.
__attribute__((visibility("hidden"))) void _NSURLSessionProtocolPerform(void (^block)(void));

// What the protocol of a task calls, on any thread. It passes the calls on to the transport thread until it is detached.
__attribute__((visibility("hidden")))
@interface _NSURLSessionProtocolClient : NSObject <NSURLProtocolClient> {
    // Only touched on the transport thread. Not retained.
    __NSCFURLSessionDataTask *_task;
}
- (id)initWithTask:(__NSCFURLSessionDataTask *)task;
- (void)_detach;
@end
