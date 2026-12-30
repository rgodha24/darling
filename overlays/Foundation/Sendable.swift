// Copyright (C) 2026 Lubos Dolezel

// Foundation's value types may cross isolation domains, as swift-foundation and swift-corelibs-foundation declare them.
// They hold copy-on-write or immutable Objective-C storage, which the compiler can't see is safe.
extension AffineTransform : @unchecked Sendable {}
extension Calendar : @unchecked Sendable {}
extension CharacterSet : @unchecked Sendable {}
extension Date : @unchecked Sendable {}
extension DateComponents : @unchecked Sendable {}
extension DateInterval : @unchecked Sendable {}
extension IndexPath : @unchecked Sendable {}
extension IndexSet : @unchecked Sendable {}
extension Locale : @unchecked Sendable {}
extension Measurement : @unchecked Sendable {}
extension PersonNameComponents : @unchecked Sendable {}
extension String.Encoding : @unchecked Sendable {}
extension TimeZone : @unchecked Sendable {}
extension URL : @unchecked Sendable {}
extension URLComponents : @unchecked Sendable {}
extension URLQueryItem : @unchecked Sendable {}
extension URLRequest : @unchecked Sendable {}
extension URLResourceValues : @unchecked Sendable {}
extension UUID : @unchecked Sendable {}

// The coders' options are set before use; each encode or decode call works on its own state.
extension JSONDecoder : @unchecked Sendable {}
extension JSONEncoder : @unchecked Sendable {}
extension PropertyListDecoder : @unchecked Sendable {}
extension PropertyListEncoder : @unchecked Sendable {}

// NSLocking.withLock, from Foundation's Swift API.
extension NSLocking {
    public func withLock<Result>(_ body: () throws -> Result) rethrows -> Result {
        lock()
        defer { unlock() }
        return try body()
    }
}
