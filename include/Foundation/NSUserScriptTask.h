#import <Foundation/NSObject.h>

#import <Foundation/NSArray.h>

@class NSArray, NSError, NSFileHandle, NSURL;

#if __BLOCKS__
typedef void (^NSUserScriptTaskCompletionHandler)(NSError *error);
typedef void (^NSUserUnixTaskCompletionHandler)(NSError *error);
#endif /* __BLOCKS__ */

@interface NSUserScriptTask : NSObject {
    // Apple's instance variable layout is not known: all state of this class and of NSUserUnixTask is behind this.
    struct _NSUserScriptTaskState *_state;
}

- (instancetype)initWithURL:(nonnull NSURL *)url error:(NSError **)error;
@property (readonly, copy, nonnull) NSURL *scriptURL;
#if __BLOCKS__
- (void)executeWithCompletionHandler:(NSUserScriptTaskCompletionHandler)handler;
#endif /* __BLOCKS__ */

@end

@interface NSUserAppleScriptTask : NSUserScriptTask {}
@end

@interface NSUserUnixTask : NSUserScriptTask {}

@property (retain, nullable) NSFileHandle *standardInput;
@property (retain, nullable) NSFileHandle *standardOutput;
@property (retain, nullable) NSFileHandle *standardError;
#if __BLOCKS__
- (void)executeWithArguments:(nullable NSArray<NSString *> *)arguments completionHandler:(NSUserUnixTaskCompletionHandler)handler;
#endif /* __BLOCKS__ */

@end

@interface NSUserAutomatorTask : NSUserScriptTask {}
@end
