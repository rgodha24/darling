#import <Foundation/NSObject.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSLegacyIvarLayout.h>

#import <Foundation/NSDictionary.h>
#import <Foundation/NSRunLoop.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSString;

typedef NS_ENUM(NSInteger, NSNetServicesError) {
    NSNetServicesUnknownError = -72000L,
    NSNetServicesCollisionError = -72001L,
    NSNetServicesNotFoundError  = -72002L,
    NSNetServicesActivityInProgress = -72003L,
    NSNetServicesBadArgumentError = -72004L,
    NSNetServicesCancelledError = -72005L,
    NSNetServicesInvalidError = -72006L,
    NSNetServicesTimeoutError = -72007L,

};

typedef NS_OPTIONS(NSUInteger, NSNetServiceOptions) {
    NSNetServiceNoAutoRename = 1UL << 0
};

@class NSArray<ObjectType>, NSData, NSDictionary<KeyType, ObjectType>, NSInputStream, NSOutputStream, NSRunLoop, NSString;
@class NSNetService, NSNetServiceBrowser;

FOUNDATION_EXPORT NSString * const NSNetServicesErrorCode;
FOUNDATION_EXPORT NSString * const NSNetServicesErrorDomain;

@protocol NSNetServiceDelegate <NSObject>
@optional

- (void)netServiceWillPublish:(NSNetService *)sender;
- (void)netServiceDidPublish:(NSNetService *)sender;
- (void)netService:(NSNetService *)sender didNotPublish:(NSDictionary<NSString *, NSNumber *> *)errorDict;
- (void)netServiceWillResolve:(NSNetService *)sender;
- (void)netServiceDidResolveAddress:(NSNetService *)sender;
- (void)netService:(NSNetService *)sender didNotResolve:(NSDictionary<NSString *, NSNumber *> *)errorDict;
- (void)netServiceDidStop:(NSNetService *)sender;
- (void)netService:(NSNetService *)sender didUpdateTXTRecordData:(NSData *)data;

@end

@protocol NSNetServiceBrowserDelegate <NSObject>
@optional

- (void)netServiceBrowserWillSearch:(NSNetServiceBrowser *)aNetServiceBrowser;
- (void)netServiceBrowserDidStopSearch:(NSNetServiceBrowser *)aNetServiceBrowser;
- (void)netServiceBrowser:(NSNetServiceBrowser *)aNetServiceBrowser didNotSearch:(NSDictionary<NSString *, NSNumber *> *)errorDict;
- (void)netServiceBrowser:(NSNetServiceBrowser *)aNetServiceBrowser didFindDomain:(NSString *)domainString moreComing:(BOOL)moreComing;
- (void)netServiceBrowser:(NSNetServiceBrowser *)aNetServiceBrowser didFindService:(NSNetService *)aNetService moreComing:(BOOL)moreComing;
- (void)netServiceBrowser:(NSNetServiceBrowser *)aNetServiceBrowser didRemoveDomain:(NSString *)domainString moreComing:(BOOL)moreComing;
- (void)netServiceBrowser:(NSNetServiceBrowser *)aNetServiceBrowser didRemoveService:(NSNetService *)aNetService moreComing:(BOOL)moreComing;

@end

@class NSNetServicesInternal;
typedef struct __CFNetService* CFNetServiceRef;
@interface NSNetService : NSObject
{
    CFNetServiceRef _netService;
    id _delegate;
    NSNetServicesInternal *_reserved;
}

+ (NSDictionary<NSString *, NSData *> *)dictionaryFromTXTRecordData:(NSData *)txtData;
+ (NSData *)dataFromTXTRecordDictionary:(NSDictionary<NSString *, NSData *> *)txtDictionary;
- (id)initWithDomain:(NSString *)domain type:(NSString *)type name:(NSString *)name port:(int)port;
- (id)initWithDomain:(NSString *)domain type:(NSString *)type name:(NSString *)name;
@property (nullable, strong) id <NSNetServiceDelegate> delegate;
- (void)setDelegate:(nullable id <NSNetServiceDelegate>)delegate;
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)removeFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
@property (readonly, copy) NSString *domain;
@property (readonly, copy) NSString *type;
@property (readonly, copy) NSString *name;
@property (readonly, nullable, copy) NSArray<NSData *> *addresses;
@property (readonly) NSInteger port;
- (void)publish;
- (void)publishWithOptions:(NSNetServiceOptions)options;
- (void)resolve;
- (void)stop;
@property (readonly, nullable, copy) NSString *hostName;
- (void)resolveWithTimeout:(NSTimeInterval)timeout;
- (BOOL)getInputStream:(out __strong NSInputStream **)inputStream outputStream:(out __strong NSOutputStream **)outputStream;
- (BOOL)setTXTRecordData:(nullable NSData *)recordData;
- (nullable NSData *)TXTRecordData;
- (void)startMonitoring;
- (void)stopMonitoring;

@end

typedef struct __CFNetServiceBrowser* CFNetServiceBrowserRef;
@interface NSNetServiceBrowser : NSObject
{
    CFNetServiceBrowserRef _netServiceBrowser;
    id _delegate;
    NS_EXTRA_SLOT_FOR_SUBCLASS(NSNetServiceBrowser)
    NS_EXTRA_IVARS_BEGIN(NSNetServiceBrowser)
    void *_tbd;
    BOOL _includesPeerToPeer;
    NS_EXTRA_IVARS_END_IN_SUPER(NSNetServiceBrowser)
}

- (id)init;
@property (nullable, strong) id <NSNetServiceBrowserDelegate> delegate;
- (void)setDelegate:(nullable id <NSNetServiceBrowserDelegate>)delegate;
- (void)scheduleInRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)removeFromRunLoop:(NSRunLoop *)aRunLoop forMode:(NSRunLoopMode)mode;
- (void)searchForBrowsableDomains;
- (void)searchForRegistrationDomains;
- (void)searchForServicesOfType:(NSString *)type inDomain:(NSString *)domainString;
- (void)stop;

@end

@interface NSNetServiceBrowser (NSNetServiceBrowserDocumented)

@property BOOL includesPeerToPeer;

@end

NS_ASSUME_NONNULL_END
