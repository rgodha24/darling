#import <Foundation/NSObject.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSRange.h>

#import <Foundation/NSRunLoop.h>
NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData;

FOUNDATION_EXPORT NSString * const NSFileHandleOperationException;
FOUNDATION_EXPORT NSNotificationName const NSFileHandleReadCompletionNotification;
FOUNDATION_EXPORT NSNotificationName const NSFileHandleReadToEndOfFileCompletionNotification;
FOUNDATION_EXPORT NSNotificationName const NSFileHandleConnectionAcceptedNotification;
FOUNDATION_EXPORT NSNotificationName const NSFileHandleDataAvailableNotification;
FOUNDATION_EXPORT NSString * const NSFileHandleNotificationDataItem;
FOUNDATION_EXPORT NSString * const NSFileHandleNotificationFileHandleItem;
FOUNDATION_EXPORT NSString * const NSFileHandleNotificationMonitorModes;

@class NSString, NSData, NSError;

NS_SWIFT_SENDABLE
@interface NSFileHandle : NSObject <NSSecureCoding>

@property (readonly, copy) NSData *availableData;
- (NSData *)readDataToEndOfFile;
- (NSData *)readDataOfLength:(NSUInteger)length;
- (void)writeData:(NSData *)data;
@property (readonly) unsigned long long offsetInFile;
- (unsigned long long)seekToEndOfFile;
- (void)seekToFileOffset:(unsigned long long)offset;
- (void)truncateFileAtOffset:(unsigned long long)offset;
- (void)synchronizeFile;
- (void)closeFile;

- (nullable NSData *)readDataToEndOfFileAndReturnError:(out NSError **)error;
- (nullable NSData *)readDataUpToLength:(NSUInteger)length error:(out NSError **)error;
- (BOOL)writeData:(NSData *)data error:(out NSError **)error;
- (BOOL)getOffset:(out nullable unsigned long long *)offsetInFile error:(out NSError **)error;
- (BOOL)seekToEndReturningOffset:(out nullable unsigned long long *)offsetInFile error:(out NSError **)error;
- (BOOL)seekToOffset:(unsigned long long)offset error:(out NSError **)error;
- (BOOL)truncateAtOffset:(unsigned long long)offset error:(out NSError **)error;
- (BOOL)synchronizeAndReturnError:(out NSError **)error;
- (BOOL)closeAndReturnError:(out NSError **)error;

@end

@interface NSFileHandle (NSFileHandleCreation)

@property (class, readonly, strong) NSFileHandle *fileHandleWithStandardInput;
@property (class, readonly, strong) NSFileHandle *fileHandleWithStandardOutput;
@property (class, readonly, strong) NSFileHandle *fileHandleWithStandardError;
@property (class, readonly, strong) NSFileHandle *fileHandleWithNullDevice;
+ (nullable instancetype)fileHandleForReadingAtPath:(NSString *)path;
+ (nullable instancetype)fileHandleForWritingAtPath:(NSString *)path;
+ (nullable instancetype)fileHandleForUpdatingAtPath:(NSString *)path;
+ (nullable instancetype)fileHandleForReadingFromURL:(NSURL *)url error:(NSError **)error;
+ (nullable instancetype)fileHandleForWritingToURL:(NSURL *)url error:(NSError **)error;
+ (nullable instancetype)fileHandleForUpdatingURL:(NSURL *)url error:(NSError **)error;

@end

@interface NSFileHandle (NSFileHandleAsynchronousAccess)

#if __BLOCKS__
@property (nullable, copy) void (^readabilityHandler)(NSFileHandle *);
#endif /* __BLOCKS__ */
#if __BLOCKS__
@property (nullable, copy) void (^writeabilityHandler)(NSFileHandle *);
#endif /* __BLOCKS__ */

- (void)readInBackgroundAndNotifyForModes:(nullable NSArray<NSRunLoopMode> *)modes;
- (void)readInBackgroundAndNotify;
- (void)readToEndOfFileInBackgroundAndNotifyForModes:(nullable NSArray<NSRunLoopMode> *)modes;
- (void)readToEndOfFileInBackgroundAndNotify;
- (void)acceptConnectionInBackgroundAndNotifyForModes:(nullable NSArray<NSRunLoopMode> *)modes;
- (void)acceptConnectionInBackgroundAndNotify;
- (void)waitForDataInBackgroundAndNotifyForModes:(nullable NSArray<NSRunLoopMode> *)modes;
- (void)waitForDataInBackgroundAndNotify;

@end

@interface NSFileHandle (NSFileHandlePlatformSpecific)

- (id)initWithFileDescriptor:(int)fd closeOnDealloc:(BOOL)closeopt;
- (id)initWithFileDescriptor:(int)fd;
@property (readonly) int fileDescriptor;

@end

NS_SWIFT_SENDABLE
@interface NSPipe : NSObject

+ (NSPipe * _Nonnull)pipe;
- (instancetype _Nonnull)init;
@property (readonly, retain) NSFileHandle * _Nonnull fileHandleForReading;
@property (readonly, retain) NSFileHandle * _Nonnull fileHandleForWriting;

@end

NS_ASSUME_NONNULL_END
