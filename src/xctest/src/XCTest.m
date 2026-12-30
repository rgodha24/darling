#import "XCTestPrivate.h"

NSErrorDomain const XCTestErrorDomain = @"com.apple.XCTestErrorDomain";

@implementation XCTest

@synthesize testRun = _testRun;

- (NSUInteger)testCaseCount { return 0; }
- (NSString *)name { return @""; }
- (Class)testRunClass { return [XCTestRun class]; }
- (NSString *)description { return self.name; }

- (void)performTest:(XCTestRun *)run
{
	[NSException raise:NSInternalInconsistencyException format:@"%@ does not implement performTest:", [self class]];
}

- (void)runTest
{
	_testRun = [self.testRunClass testRunWithTest:self];
	[self performTest:_testRun];
}

- (void)setUpWithCompletionHandler:(void (^)(NSError *))completion { completion(nil); }
- (BOOL)setUpWithError:(NSError **)error { return YES; }
- (void)setUp {}
- (void)tearDown {}
- (BOOL)tearDownWithError:(NSError **)error { return YES; }
- (void)tearDownWithCompletionHandler:(void (^)(NSError *))completion { completion(nil); }

@end
