#import <XCTest/XCTestDefines.h>
#import <XCTest/XCTIssue.h>
#include <math.h>

NS_ASSUME_NONNULL_BEGIN

/// Records a failure of the running test. The assertion macros call it.
XCT_EXPORT void _XCTRecordAssertionFailure(const char *file, NSUInteger line, NSString *failure, NSString *_Nullable format, ...) NS_FORMAT_FUNCTION(4, 5) NS_REFINED_FOR_SWIFT;
XCT_EXPORT void _XCTRecordCaughtException(const char *file, NSUInteger line, NSString *assertion, id _Nullable exception, NSString *_Nullable format, ...) NS_FORMAT_FUNCTION(5, 6) NS_REFINED_FOR_SWIFT;
XCT_EXPORT NSString *_XCTDescribeValue(const void *value, const char *objCType) NS_REFINED_FOR_SWIFT;
XCT_EXPORT void _XCTSkipTest(const char *file, NSUInteger line, NSString *_Nullable explanation, NSString *_Nullable format, ...) NS_FORMAT_FUNCTION(4, 5) __attribute__((noreturn)) NS_REFINED_FOR_SWIFT;

NS_ASSUME_NONNULL_END

#ifndef XCT_FILE
#define XCT_FILE __FILE__
#define XCT_LINE __LINE__
#endif

#define _XCTDescribe(value) ({ __typeof__(value) _xctDescribed = (value); _XCTDescribeValue(&_xctDescribed, @encode(__typeof__(value))); })

#define _XCTCheck(name, statements, ...) \
({ \
	@try { \
		statements \
	} \
	@catch (_XCTInterruption *_xctInterruption) { @throw; } \
	@catch (id _xctException) { \
		_XCTRecordCaughtException(XCT_FILE, XCT_LINE, @name, _xctException, @"" __VA_ARGS__); \
	} \
})

#define _XCTCompare(name, left, right, condition, relation, ...) \
	_XCTCheck(name, \
		__typeof__(left) _xctLeft = (left); \
		__typeof__(right) _xctRight = (right); \
		if (!(condition)) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"%s failed: (\"%@\") %s (\"%@\")", \
				name, _XCTDescribe(_xctLeft), relation, _XCTDescribe(_xctRight)], @"" __VA_ARGS__);, __VA_ARGS__)

#define _XCTCompareAccuracy(name, left, right, accuracy, wanted, relation, ...) \
	_XCTCheck(name, \
		__typeof__(left) _xctLeft = (left); \
		__typeof__(right) _xctRight = (right); \
		__typeof__(accuracy) _xctAccuracy = (accuracy); \
		BOOL _xctEqual = _xctLeft == _xctRight || fabs((double) _xctLeft - (double) _xctRight) <= fabs((double) _xctAccuracy); \
		if (_xctEqual != (wanted)) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"%s failed: (\"%@\") %s (\"%@\") +/- (\"%@\")", \
				name, _XCTDescribe(_xctLeft), relation, _XCTDescribe(_xctRight), _XCTDescribe(_xctAccuracy)], @"" __VA_ARGS__);, __VA_ARGS__)

#define _XCTCompareObjects(name, left, right, wanted, relation, ...) \
	_XCTCheck(name, \
		id _xctLeft = (left); \
		id _xctRight = (right); \
		if ((_xctLeft == _xctRight || [_xctLeft isEqual:_xctRight]) != (wanted)) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"%s failed: (\"%@\") %s (\"%@\")", \
				name, _xctLeft, relation, _xctRight], @"" __VA_ARGS__);, __VA_ARGS__)

#define _XCTCondition(name, condition, detail, ...) \
	_XCTCheck(name, \
		if (!(condition)) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, @name " failed" detail, @"" __VA_ARGS__);, __VA_ARGS__)

#define XCTFail(...) _XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, @"failed", @"" __VA_ARGS__)
#define XCTAssert(expression, ...) _XCTCondition("XCTAssertTrue", (expression), "", __VA_ARGS__)
#define XCTAssertTrue(expression, ...) _XCTCondition("XCTAssertTrue", (expression), "", __VA_ARGS__)
#define XCTAssertFalse(expression, ...) _XCTCondition("XCTAssertFalse", !(expression), "", __VA_ARGS__)
#define XCTAssertNotNil(expression, ...) _XCTCondition("XCTAssertNotNil", (expression) != nil, "", __VA_ARGS__)
#define XCTAssertNil(expression, ...) \
	_XCTCheck("XCTAssertNil", \
		id _xctValue = (expression); \
		if (_xctValue != nil) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"XCTAssertNil failed: \"%@\"", _xctValue], @"" __VA_ARGS__);, __VA_ARGS__)

#define XCTAssertEqualObjects(left, right, ...) _XCTCompareObjects("XCTAssertEqualObjects", left, right, YES, "is not equal to", __VA_ARGS__)
#define XCTAssertNotEqualObjects(left, right, ...) _XCTCompareObjects("XCTAssertNotEqualObjects", left, right, NO, "is equal to", __VA_ARGS__)
#define XCTAssertIdentical(left, right, ...) \
	_XCTCheck("XCTAssertIdentical", id _xctLeft = (left); id _xctRight = (right); \
		if (_xctLeft != _xctRight) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"XCTAssertIdentical failed: (\"%@\") is not identical to (\"%@\")", _xctLeft, _xctRight], @"" __VA_ARGS__);, __VA_ARGS__)
#define XCTAssertNotIdentical(left, right, ...) \
	_XCTCheck("XCTAssertNotIdentical", id _xctLeft = (left); id _xctRight = (right); \
		if (_xctLeft == _xctRight) \
			_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [NSString stringWithFormat:@"XCTAssertNotIdentical failed: (\"%@\") is identical to (\"%@\")", _xctLeft, _xctRight], @"" __VA_ARGS__);, __VA_ARGS__)

#define XCTAssertEqual(left, right, ...) _XCTCompare("XCTAssertEqual", left, right, _xctLeft == _xctRight, "is not equal to", __VA_ARGS__)
#define XCTAssertNotEqual(left, right, ...) _XCTCompare("XCTAssertNotEqual", left, right, _xctLeft != _xctRight, "is equal to", __VA_ARGS__)
#define XCTAssertGreaterThan(left, right, ...) _XCTCompare("XCTAssertGreaterThan", left, right, _xctLeft > _xctRight, "is not greater than", __VA_ARGS__)
#define XCTAssertGreaterThanOrEqual(left, right, ...) _XCTCompare("XCTAssertGreaterThanOrEqual", left, right, _xctLeft >= _xctRight, "is less than", __VA_ARGS__)
#define XCTAssertLessThan(left, right, ...) _XCTCompare("XCTAssertLessThan", left, right, _xctLeft < _xctRight, "is not less than", __VA_ARGS__)
#define XCTAssertLessThanOrEqual(left, right, ...) _XCTCompare("XCTAssertLessThanOrEqual", left, right, _xctLeft <= _xctRight, "is greater than", __VA_ARGS__)
#define XCTAssertEqualWithAccuracy(left, right, accuracy, ...) _XCTCompareAccuracy("XCTAssertEqualWithAccuracy", left, right, accuracy, YES, "is not equal to", __VA_ARGS__)
#define XCTAssertNotEqualWithAccuracy(left, right, accuracy, ...) _XCTCompareAccuracy("XCTAssertNotEqualWithAccuracy", left, right, accuracy, NO, "is equal to", __VA_ARGS__)

// The class of the exception that ends a test after its first failure when continueAfterFailure is NO.
NS_SWIFT_UNAVAILABLE("The interruption of a test is not caught")
@interface _XCTInterruption : NSObject
@end

#define _XCTThrows(name, expression, handlers, failure, ...) \
({ \
	NSString *_xctFailure = failure; \
	@try { (void) (expression); } \
	@catch (_XCTInterruption *_xctInterruption) { @throw; } \
	handlers \
	if (_xctFailure != nil) \
		_XCTRecordAssertionFailure(XCT_FILE, XCT_LINE, [@name " failed: " stringByAppendingString:_xctFailure], @"" __VA_ARGS__); \
})

#define XCTAssertThrows(expression, ...) \
	_XCTThrows("XCTAssertThrows", expression, @catch (...) { _xctFailure = nil; }, @"did not throw", __VA_ARGS__)
#define XCTAssertNoThrow(expression, ...) \
	_XCTThrows("XCTAssertNoThrow", expression, \
		@catch (NSException *_xctException) { _xctFailure = [NSString stringWithFormat:@"threw \"%@: %@\"", _xctException.name, _xctException.reason]; } \
		@catch (...) { _xctFailure = @"threw an object that is not an NSException"; }, nil, __VA_ARGS__)
#define XCTAssertThrowsSpecific(expression, exceptionClass, ...) \
	_XCTThrows("XCTAssertThrowsSpecific", expression, @catch (exceptionClass *_xctException) { _xctFailure = nil; } \
		@catch (...) { _xctFailure = @"threw an exception of another class than " #exceptionClass; }, @"did not throw", __VA_ARGS__)
#define XCTAssertThrowsSpecificNamed(expression, exceptionClass, exceptionName, ...) \
	_XCTThrows("XCTAssertThrowsSpecificNamed", expression, \
		@catch (exceptionClass *_xctException) { _xctFailure = [_xctException.name isEqualToString:(exceptionName)] ? nil : \
			[NSString stringWithFormat:@"threw \"%@\" instead of \"%@\"", _xctException.name, (exceptionName)]; } \
		@catch (...) { _xctFailure = @"threw an exception of another class than " #exceptionClass; }, @"did not throw", __VA_ARGS__)
#define XCTAssertNoThrowSpecific(expression, exceptionClass, ...) \
	_XCTThrows("XCTAssertNoThrowSpecific", expression, @catch (exceptionClass *_xctException) { \
		_xctFailure = [NSString stringWithFormat:@"threw \"%@\"", _xctException]; } @catch (...) {}, nil, __VA_ARGS__)
#define XCTAssertNoThrowSpecificNamed(expression, exceptionClass, exceptionName, ...) \
	_XCTThrows("XCTAssertNoThrowSpecificNamed", expression, @catch (exceptionClass *_xctException) { \
		if ([_xctException.name isEqualToString:(exceptionName)]) _xctFailure = [NSString stringWithFormat:@"threw \"%@\"", _xctException]; } \
		@catch (...) {}, nil, __VA_ARGS__)

#define XCTSkip(...) _XCTSkipTest(XCT_FILE, XCT_LINE, nil, @"" __VA_ARGS__)
#define XCTSkipIf(expression, ...) \
	({ if (expression) _XCTSkipTest(XCT_FILE, XCT_LINE, @"required false value but got true", @"" __VA_ARGS__); })
#define XCTSkipUnless(expression, ...) \
	({ if (!(expression)) _XCTSkipTest(XCT_FILE, XCT_LINE, @"required true value but got false", @"" __VA_ARGS__); })
