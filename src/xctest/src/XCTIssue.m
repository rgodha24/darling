#import "XCTestPrivate.h"

@implementation XCTSourceCodeLocation

@synthesize fileURL = _fileURL;
@synthesize lineNumber = _lineNumber;

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)initWithFileURL:(NSURL *)fileURL lineNumber:(NSInteger)lineNumber
{
	self = [super init];
	if (self != nil)
	{
		_fileURL = fileURL;
		_lineNumber = lineNumber;
	}
	return self;
}

- (instancetype)initWithFilePath:(NSString *)filePath lineNumber:(NSInteger)lineNumber
{
	return [self initWithFileURL:[NSURL fileURLWithPath:filePath isDirectory:NO] lineNumber:lineNumber];
}

- (instancetype)initWithCoder:(NSCoder *)coder
{
	return [self initWithFileURL:[coder decodeObjectOfClass:[NSURL class] forKey:@"fileURL"] lineNumber:[coder decodeIntegerForKey:@"lineNumber"]];
}

- (void)encodeWithCoder:(NSCoder *)coder
{
	[coder encodeObject:_fileURL forKey:@"fileURL"];
	[coder encodeInteger:_lineNumber forKey:@"lineNumber"];
}

- (BOOL)isEqual:(id)other
{
	return [other isKindOfClass:[XCTSourceCodeLocation class]] && [_fileURL isEqual:[other fileURL]] && _lineNumber == [(XCTSourceCodeLocation *) other lineNumber];
}

- (NSUInteger)hash { return _fileURL.hash ^ _lineNumber; }
- (NSString *)description { return [NSString stringWithFormat:@"%@:%ld", _fileURL.path, (long) _lineNumber]; }

@end

@implementation XCTSourceCodeContext

@synthesize location = _location;

+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)initWithLocation:(XCTSourceCodeLocation *)location
{
	self = [super init];
	if (self != nil)
		_location = location;
	return self;
}

- (instancetype)init { return [self initWithLocation:nil]; }

- (instancetype)initWithCoder:(NSCoder *)coder
{
	return [self initWithLocation:[coder decodeObjectOfClass:[XCTSourceCodeLocation class] forKey:@"location"]];
}

- (void)encodeWithCoder:(NSCoder *)coder { [coder encodeObject:_location forKey:@"location"]; }

@end

@interface XCTIssue ()
{
@protected
	XCTIssueType _type;
	NSString *_compactDescription;
	NSString *_detailedDescription;
	XCTSourceCodeContext *_sourceCodeContext;
	NSError *_associatedError;
	NSArray<XCTAttachment *> *_attachments;
}
@end

@implementation XCTIssue

@synthesize type = _type;
@synthesize compactDescription = _compactDescription;
@synthesize detailedDescription = _detailedDescription;
@synthesize sourceCodeContext = _sourceCodeContext;
@synthesize associatedError = _associatedError;
@synthesize attachments = _attachments;

- (instancetype)initWithType:(XCTIssueType)type compactDescription:(NSString *)compactDescription detailedDescription:(NSString *)detailedDescription
	sourceCodeContext:(XCTSourceCodeContext *)sourceCodeContext associatedError:(NSError *)associatedError attachments:(NSArray<XCTAttachment *> *)attachments
{
	self = [super init];
	if (self != nil)
	{
		_type = type;
		_compactDescription = [compactDescription copy];
		_detailedDescription = [detailedDescription copy];
		_sourceCodeContext = sourceCodeContext;
		_associatedError = associatedError;
		_attachments = [attachments copy];
	}
	return self;
}

- (instancetype)initWithType:(XCTIssueType)type compactDescription:(NSString *)compactDescription
{
	return [self initWithType:type compactDescription:compactDescription detailedDescription:nil sourceCodeContext:[XCTSourceCodeContext new] associatedError:nil attachments:@[]];
}

- (id)xct_copyAs:(Class)issueClass
{
	return [[issueClass alloc] initWithType:_type compactDescription:_compactDescription detailedDescription:_detailedDescription
		sourceCodeContext:_sourceCodeContext associatedError:_associatedError attachments:_attachments];
}

- (id)copyWithZone:(NSZone *)zone { return [self xct_copyAs:[XCTIssue class]]; }
- (id)mutableCopyWithZone:(NSZone *)zone { return [self xct_copyAs:[XCTMutableIssue class]]; }
- (NSString *)description { return _detailedDescription ?: _compactDescription; }

@end

@implementation XCTMutableIssue

@dynamic type, compactDescription, detailedDescription, sourceCodeContext, associatedError, attachments;

- (void)setType:(XCTIssueType)type { _type = type; }
- (void)setCompactDescription:(NSString *)description { _compactDescription = [description copy]; }
- (void)setDetailedDescription:(NSString *)description { _detailedDescription = [description copy]; }
- (void)setSourceCodeContext:(XCTSourceCodeContext *)context { _sourceCodeContext = context; }
- (void)setAssociatedError:(NSError *)error { _associatedError = error; }
- (void)setAttachments:(NSArray<XCTAttachment *> *)attachments { _attachments = [attachments copy]; }
- (void)addAttachment:(XCTAttachment *)attachment { _attachments = [_attachments arrayByAddingObject:attachment]; }

@end

@implementation XCTAttachment
{
	NSData *_payload;
}

@synthesize uniformTypeIdentifier = _uniformTypeIdentifier;
@synthesize name = _name;
@synthesize userInfo = _userInfo;
@synthesize lifetime = _lifetime;

- (instancetype)initWithUniformTypeIdentifier:(NSString *)identifier name:(NSString *)name payload:(NSData *)payload userInfo:(NSDictionary *)userInfo
{
	self = [super init];
	if (self != nil)
	{
		_uniformTypeIdentifier = [identifier copy] ?: @"public.data";
		_name = [name copy];
		_payload = [payload copy];
		_userInfo = [userInfo copy];
		_lifetime = XCTAttachmentLifetimeDeleteOnSuccess;
	}
	return self;
}

+ (instancetype)attachmentWithData:(NSData *)payload { return [self attachmentWithData:payload uniformTypeIdentifier:@"public.data"]; }

+ (instancetype)attachmentWithData:(NSData *)payload uniformTypeIdentifier:(NSString *)identifier
{
	return [[self alloc] initWithUniformTypeIdentifier:identifier name:nil payload:payload userInfo:nil];
}

+ (instancetype)attachmentWithString:(NSString *)string
{
	return [self attachmentWithData:[string dataUsingEncoding:NSUTF8StringEncoding] uniformTypeIdentifier:@"public.plain-text"];
}

+ (instancetype)attachmentWithPlistObject:(id)object
{
	NSError *error;
	NSData *data = [NSPropertyListSerialization dataWithPropertyList:object format:NSPropertyListXMLFormat_v1_0 options:0 error:&error];
	if (data == nil)
		[NSException raise:NSInvalidArgumentException format:@"The object is not a property list: %@", error];
	return [self attachmentWithData:data uniformTypeIdentifier:@"com.apple.property-list"];
}

+ (instancetype)attachmentWithContentsOfFileAtURL:(NSURL *)url
{
	NSData *data = [NSData dataWithContentsOfURL:url];
	if (data == nil)
		return nil;
	NSString *identifier = nil;
	[url getResourceValue:&identifier forKey:NSURLTypeIdentifierKey error:NULL];
	return [[self alloc] initWithUniformTypeIdentifier:identifier name:url.lastPathComponent payload:data userInfo:nil];
}

@end

@interface XCTRunningActivity : NSObject <XCTActivity>
@property (copy) NSString *name;
@end

@implementation XCTRunningActivity
- (void)addAttachment:(XCTAttachment *)attachment {} // There is no result bundle to keep it in.
@end

@implementation XCTContext

+ (void)runActivityNamed:(NSString *)name block:(void (NS_NOESCAPE ^)(id<XCTActivity>))block
{
	XCTRunningActivity *activity = [XCTRunningActivity new];
	activity.name = name;
	block(activity);
}

@end

@implementation XCTExpectedFailure

@synthesize failureReason = _failureReason;
@synthesize issue = _issue;

- (instancetype)initWithReason:(NSString *)reason issue:(XCTIssue *)issue
{
	self = [super init];
	if (self != nil)
	{
		_failureReason = [reason copy];
		_issue = [issue copy];
	}
	return self;
}

@end

@implementation XCTExpectedFailureOptions

@synthesize issueMatcher = _issueMatcher;
@synthesize enabled = _enabled;
@synthesize strict = _strict;

- (instancetype)init
{
	self = [super init];
	if (self != nil)
	{
		_enabled = YES;
		_strict = YES;
	}
	return self;
}

+ (instancetype)nonStrictOptions
{
	XCTExpectedFailureOptions *options = [self new];
	options.strict = NO;
	return options;
}

@end
