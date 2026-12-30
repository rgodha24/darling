#import <Foundation/NSCoder.h>
#import <xpc/xpc.h>

NS_ASSUME_NONNULL_BEGIN


@class NSXPCConnection;

@interface NSXPCCoder : NSCoder {
    id<NSObject> _userInfo;
    NSXPCConnection *_connection;
}

@property(nullable, retain) id<NSObject> userInfo;
@property(nullable, readonly) NSXPCConnection *connection;

- (void) encodeXPCObject: (xpc_object_t) object
                  forKey: (NSString *) key;

- (xpc_object_t) decodeXPCObjectOfType: (xpc_type_t) type
                                forKey: (NSString *) key;

@end

NS_ASSUME_NONNULL_END
