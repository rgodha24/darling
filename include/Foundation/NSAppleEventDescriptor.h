#ifndef NSAPPLEEVENTDESCRIPTOR_H
#define NSAPPLEEVENTDESCRIPTOR_H
#include <TargetConditionals.h>
// Apple Events are macOS-only: iOS has no AE framework and no NSAppleEvent* classes.
#if TARGET_OS_OSX
#include <Foundation/NSObject.h>
#include <Foundation/NSData.h>
#include <Foundation/NSString.h>
#include <Foundation/NSDate.h>
#include <MacTypes.h>
#include <sys/types.h>

// AE is a subframework of CoreServices: <AE/AE.h> is only found through the umbrella.
#include <CoreServices/CoreServices.h>

@class NSURL, NSError;

// We have proper headers for AppleEvents now
/*
typedef int AEEventClass;
typedef int AEEventID;
typedef int AEReturnID;
typedef UInt32 AEKeyword;
typedef int AETransactionID;
typedef int DescType;

struct AEDesc;
*/

@interface NSAppleEventDescriptor : NSObject <NSCopying>
{
    AEDesc _desc;
}

+ (nonnull NSAppleEventDescriptor *)appleEventWithEventClass:(AEEventClass)eventClass
                                             eventID:(AEEventID)eventID
                                    targetDescriptor:(nullable NSAppleEventDescriptor *)addressDescriptor
                                            returnID:(AEReturnID)returnID
                                       transactionID:(AETransactionID)transactionID;

+ (nonnull NSAppleEventDescriptor *)descriptorWithBoolean:(Boolean)boolean;
+ (NSAppleEventDescriptor *)descriptorWithDescriptorType:(DescType)descriptorType
                                                   bytes:(const void *)bytes
                                                  length:(NSUInteger)byteCount;

+ (NSAppleEventDescriptor *)descriptorWithDescriptorType:(DescType)descriptorType
                                                    data:(NSData *)data;

+ (nonnull NSAppleEventDescriptor *)descriptorWithEnumCode:(OSType)enumerator;
+ (nonnull NSAppleEventDescriptor *)descriptorWithInt32:(SInt32)signedInt;
+ (nonnull NSAppleEventDescriptor *)descriptorWithString:(nonnull NSString *)string;
+ (nonnull NSAppleEventDescriptor *)descriptorWithTypeCode:(OSType)typeCode;
+ (nonnull NSAppleEventDescriptor *)listDescriptor;
+ (nonnull NSAppleEventDescriptor *)nullDescriptor;
+ (nonnull NSAppleEventDescriptor *)recordDescriptor;

- (id)initListDescriptor;
- (id)initRecordDescriptor;
- (nonnull id)initWithAEDescNoCopy:(const struct AEDesc *)aeDesc;
- (nullable id)initWithDescriptorType:(DescType)descriptorType
                       bytes:(const void *)bytes
                      length:(NSUInteger)byteCount;
- (nullable id)initWithDescriptorType:(DescType)descriptorType
                        data:(nullable NSData *)data;
- (nonnull id)initWithEventClass:(AEEventClass)eventClass
                 eventID:(AEEventID)eventID
        targetDescriptor:(nullable NSAppleEventDescriptor *)addressDescriptor
                returnID:(AEReturnID)returnID
           transactionID:(AETransactionID)transactionID;

@property (nonatomic, readonly) const struct AEDesc *aeDesc;
- (nullable NSAppleEventDescriptor *)attributeDescriptorForKeyword:(AEKeyword)keyword;

@property (nonatomic, readonly) Boolean booleanValue;
@property (nonatomic, readonly) SInt32 int32Value;
@property (nonatomic, readonly, copy, nullable) NSString *stringValue;

@property (nonatomic, readonly) DescType descriptorType;
@property (nonatomic, readonly) OSType enumCodeValue;
@property (nonatomic, readonly) AEEventClass eventClass;
@property (nonatomic, readonly) AEEventID eventID;
@property (nonatomic, readonly) AETransactionID transactionID;
@property (nonatomic, readonly) OSType typeCodeValue;

- (nullable NSAppleEventDescriptor *)coerceToDescriptorType:(DescType)descriptorType;
@property (nonatomic, readonly, copy, nonnull) NSData *data;
- (nullable NSAppleEventDescriptor *)descriptorAtIndex:(NSInteger)anIndex;
- (nullable NSAppleEventDescriptor *)descriptorForKeyword:(AEKeyword)keyword;

- (void)insertDescriptor:(nonnull NSAppleEventDescriptor *)descriptor
                 atIndex:(NSInteger)anIndex;
- (void)removeDescriptorAtIndex:(NSInteger)anIndex;
- (void)removeDescriptorWithKeyword:(AEKeyword)keyword;
- (void)removeParamDescriptorWithKeyword:(AEKeyword)keyword;

- (AEKeyword)keywordForDescriptorAtIndex:(NSInteger)anIndex;
@property (nonatomic, readonly) NSInteger numberOfItems;
- (nullable NSAppleEventDescriptor *)paramDescriptorForKeyword:(AEKeyword)keyword;
@property (nonatomic, readonly) AEReturnID returnID;

- (void)setAttributeDescriptor:(nonnull NSAppleEventDescriptor *)descriptor
                    forKeyword:(AEKeyword)keyword;
- (void)setDescriptor:(nonnull NSAppleEventDescriptor *)descriptor
           forKeyword:(AEKeyword)keyword;
- (void)setParamDescriptor:(nonnull NSAppleEventDescriptor *)descriptor
                forKeyword:(AEKeyword)keyword;

@end

typedef NS_OPTIONS(NSUInteger, NSAppleEventSendOptions) {
    NSAppleEventSendNoReply = 0x00000001,
    NSAppleEventSendQueueReply = 0x00000002,
    NSAppleEventSendWaitForReply = 0x00000003,
    NSAppleEventSendNeverInteract = 0x00000010,
    NSAppleEventSendCanInteract = 0x00000020,
    NSAppleEventSendAlwaysInteract = 0x00000030,
    NSAppleEventSendCanSwitchLayer = 0x00000040,
    NSAppleEventSendDontRecord = 0x00001000,
    NSAppleEventSendDontExecute = 0x00002000,
    NSAppleEventSendDontAnnotate = 0x00010000,
    NSAppleEventSendDefaultOptions = NSAppleEventSendWaitForReply | NSAppleEventSendCanInteract
};

@interface NSAppleEventDescriptor (NSAppleEventDescriptorValues)
+ (nonnull NSAppleEventDescriptor *)descriptorWithDouble:(double)doubleValue;
+ (nonnull NSAppleEventDescriptor *)descriptorWithDate:(nonnull NSDate *)date;
+ (nonnull NSAppleEventDescriptor *)descriptorWithFileURL:(nonnull NSURL *)fileURL;
+ (nonnull NSAppleEventDescriptor *)descriptorWithApplicationURL:(nonnull NSURL *)applicationURL;
+ (nonnull NSAppleEventDescriptor *)descriptorWithBundleIdentifier:(nonnull NSString *)bundleIdentifier;
+ (nonnull NSAppleEventDescriptor *)descriptorWithProcessIdentifier:(pid_t)processIdentifier;
+ (nonnull NSAppleEventDescriptor *)currentProcessDescriptor;
@property (nonatomic, readonly) double doubleValue;
@property (nonatomic, readonly, copy, nullable) NSDate *dateValue;
@property (nonatomic, readonly, copy, nullable) NSURL *fileURLValue;
@property (nonatomic, readonly) BOOL isRecordDescriptor;
- (nullable NSAppleEventDescriptor *)sendEventWithOptions:(NSAppleEventSendOptions)sendOptions timeout:(NSTimeInterval)timeoutInSeconds error:(NSError **)error;
@end

#endif /* TARGET_OS_OSX */
#endif
