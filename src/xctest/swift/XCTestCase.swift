@_exported import XCTest
import Foundation
@_implementationOnly import XCTestPrivate

/// Moves a value that its user does not share between threads into a closure that has to be Sendable.
private struct Transfer<Value>: @unchecked Sendable {
    let value: Value
}

/// Runs a wait, which blocks, on a thread that belongs neither to the main actor nor to the cooperative pool.
private func onWaitingThread<Result>(_ wait: @escaping () -> Result) async -> Result {
    let work = Transfer(value: wait)
    let result: Transfer<Result> = await withCheckedContinuation { continuation in
        Thread.detachNewThread { continuation.resume(returning: Transfer(value: work.value())) }
    }
    return result.value
}

@available(macOS 10.15, *)
extension XCTestCase {

    /// Registers a block that runs after the test ends and before `tearDown()`.
    public func addTeardownBlock(_ block: @escaping @Sendable () async throws -> Void) {
        xct_addAsyncTeardownBlock { completion in
            let completion = Transfer(value: completion)
            Task {
                do {
                    try await block()
                    completion.value?(nil)
                } catch {
                    completion.value?(error as NSError)
                }
            }
        }
    }

    /// Waits until the expectations are fulfilled, without blocking the actor of the caller.
    public nonisolated func fulfillment(of expectations: [XCTestExpectation], timeout seconds: TimeInterval = .infinity, enforceOrder enforceOrderOfFulfillment: Bool = false) async {
        let testCase = Transfer(value: self)
        await onWaitingThread {
            testCase.value.wait(for: expectations, timeout: seconds, enforceOrder: enforceOrderOfFulfillment)
        }
    }
}

@available(macOS 10.15, *)
extension XCTWaiter {

    /// Waits until the expectations are fulfilled, without blocking the actor of the caller.
    public nonisolated func fulfillment(of expectations: [XCTestExpectation], timeout seconds: TimeInterval = .infinity, enforceOrder enforceOrderOfFulfillment: Bool = false) async -> XCTWaiter.Result {
        let waiter = Transfer(value: self)
        return await onWaitingThread {
            waiter.value.wait(for: expectations, timeout: seconds, enforceOrder: enforceOrderOfFulfillment)
        }
    }

    /// Waits with a new waiter until the expectations are fulfilled, without blocking the actor of the caller.
    public static func fulfillment(of expectations: [XCTestExpectation], timeout seconds: TimeInterval = .infinity, enforceOrder enforceOrderOfFulfillment: Bool = false) async -> XCTWaiter.Result {
        await XCTWaiter().fulfillment(of: expectations, timeout: seconds, enforceOrder: enforceOrderOfFulfillment)
    }
}

extension XCTContext {

    /// Runs a block as a named part of the test.
    public class func runActivity<Result>(named name: String, block: (XCTActivity) throws -> Result) rethrows -> Result {
        func run(_ block: (XCTActivity) throws -> Result, _ rethrow: (Error) throws -> Never) rethrows -> Result {
            var result: Swift.Result<Result, Error>?
            __runActivityNamed(name) { activity in
                result = Swift.Result { try block(activity) }
            }
            switch result! {
            case .success(let value): return value
            case .failure(let error): try rethrow(error)
            }
        }
        return try run(block) { throw $0 }
    }
}

// MARK: Expected failures

extension XCTExpectedFailure {
    public typealias Options = XCTExpectedFailureOptions
}

/// Expects a failure in the rest of the test.
public func XCTExpectFailure(_ failureReason: String? = nil, enabled: Bool? = nil, strict: Bool? = nil, issueMatcher: ((XCTIssue) -> Bool)? = nil) {
    XCTExpectFailure(failureReason, options: makeOptions(enabled: enabled, strict: strict, issueMatcher: issueMatcher))
}

/// Expects a failure in the rest of the test.
public func XCTExpectFailure(_ failureReason: String? = nil, options: XCTExpectedFailure.Options) {
    __XCTExpectFailureWithOptions(failureReason, options)
}

/// Expects a failure in the block.
public func XCTExpectFailure<Result>(_ failureReason: String? = nil, enabled: Bool? = nil, strict: Bool? = nil, failingBlock: () throws -> Result, issueMatcher: ((XCTIssue) -> Bool)? = nil) rethrows -> Result {
    try XCTExpectFailure(failureReason, options: makeOptions(enabled: enabled, strict: strict, issueMatcher: issueMatcher), failingBlock: failingBlock)
}

/// Expects a failure in the block.
public func XCTExpectFailure<Result>(_ failureReason: String? = nil, options: XCTExpectedFailure.Options, failingBlock: () throws -> Result) rethrows -> Result {
    let testCase = options.isEnabled ? XCTestCase.xct_current() : nil
    testCase?.xct_pushExpectedFailure(failureReason, options: options)
    defer { testCase?.xct_popExpectedFailure() }
    return try failingBlock()
}

private func makeOptions(enabled: Bool?, strict: Bool?, issueMatcher: ((XCTIssue) -> Bool)?) -> XCTExpectedFailure.Options {
    let options = XCTExpectedFailure.Options()
    options.isEnabled = enabled ?? options.isEnabled
    options.isStrict = strict ?? options.isStrict
    options.issueMatcher = issueMatcher
    return options
}
