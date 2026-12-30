#import <Foundation/NSObject.h>

NS_ASSUME_NONNULL_BEGIN

@class NSDictionary<KeyType, ObjectType>, NSString, NSURL;

@class NSData, NSMutableDictionary<KeyType, ObjectType>, NSDictionary<KeyType, ObjectType>, NSError, NSURL;

typedef NS_OPTIONS(NSUInteger, NSFileWrapperReadingOptions) {
    NSFileWrapperReadingImmediate = 1 << 0,
    NSFileWrapperReadingWithoutMapping = 1 << 1
};

typedef NS_OPTIONS(NSUInteger, NSFileWrapperWritingOptions) {
    NSFileWrapperWritingAtomic = 1 << 0,
    NSFileWrapperWritingWithNameUpdating = 1 << 1
};

@interface NSFileWrapper : NSObject<NSCoding> {
    @protected
    NSString *_path;
    NSMutableDictionary *_fileAttributes;
    NSString *_filename;
    NSString *_preferredFilename;
    id _icon;
}

- (nullable id)initWithURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError;
- (id)initDirectoryWithFileWrappers:(NSDictionary<NSString *, NSFileWrapper *> *)childrenByPreferredName;
- (id)initRegularFileWithContents:(NSData *)contents;
- (id)initSymbolicLinkWithDestinationURL:(NSURL *)url;
- (nullable id)initWithSerializedRepresentation:(NSData *)serializeRepresentation;
@property (readonly, getter=isDirectory) BOOL directory;
@property (readonly, getter=isRegularFile) BOOL regularFile;
@property (readonly, getter=isSymbolicLink) BOOL symbolicLink;
@property (nullable, copy) NSString *preferredFilename;
@property (nullable, copy) NSString *filename;
@property (copy) NSDictionary<NSString *, id> *fileAttributes;
- (BOOL)matchesContentsOfURL:(NSURL *)url;
- (BOOL)readFromURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError;
- (BOOL)writeToURL:(NSURL *)url options:(NSFileWrapperWritingOptions)options originalContentsURL:(nullable NSURL *)originalContentsURL error:(NSError **)outError;
- (BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomicFlag updateFilenames:(BOOL)updateFilenamesFlag NS_DEPRECATED_MAC(10_0, 10_6, "Use -writeToURL:options:originalContentsURL:error: instead");
@property (nullable, readonly, copy) NSData *serializedRepresentation;
- (NSString *)addFileWrapper:(NSFileWrapper *)child;
- (NSString *)addRegularFileWithContents:(NSData *)data preferredFilename:(NSString *)fileName;
- (void)removeFileWrapper:(NSFileWrapper *)child;
@property (nullable, readonly, copy) NSDictionary<NSString *, NSFileWrapper *> *fileWrappers;
- (nullable NSString *)keyForFileWrapper:(NSFileWrapper *)child NS_SWIFT_NAME(keyForChildFileWrapper(_:));
@property (nullable, readonly, copy) NSData *regularFileContents;
@property (nullable, readonly, copy) NSURL *symbolicLinkDestinationURL;

@end

@interface NSFileWrapper (NSFileWrapperDocumented)

- (nullable id) initWithPath:(NSString *)path;
- (id) initSymbolicLinkWithDestination:(NSString *)path;
- (NSString *)symbolicLinkDestination;
- (BOOL) needsToBeUpdatedFromPath:(NSString *)path;
- (BOOL) updateFromPath:(NSString *)path;

@end

NS_ASSUME_NONNULL_END
