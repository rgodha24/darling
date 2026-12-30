#import <XCTest/XCAbstractTest.h>

NS_ASSUME_NONNULL_BEGIN

/// A named list of tests that run together.
@interface XCTestSuite : XCTest

@property (class, readonly) XCTestSuite *defaultTestSuite;
+ (instancetype)testSuiteForBundlePath:(NSString *)bundlePath;
/// The tests of a class ("Class") or one test ("Class/method").
+ (instancetype)testSuiteForTestCaseWithName:(NSString *)name;
+ (instancetype)testSuiteForTestCaseClass:(Class)testCaseClass;
+ (instancetype)testSuiteWithName:(NSString *)name;
- (instancetype)initWithName:(NSString *)name NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)addTest:(XCTest *)test;
@property (readonly, copy) NSArray<__kindof XCTest *> *tests;

@end

NS_ASSUME_NONNULL_END
