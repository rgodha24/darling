// Copyright (C) 2026 Lubos Dolezel

// Dispatch's thread-safe objects and its values may cross isolation domains. SwiftNIO, for one, relies on that on Darwin:
// it imports Dispatch as @preconcurrency only elsewhere.
extension DispatchData : @unchecked Sendable {}
extension DispatchGroup : @unchecked Sendable {}
extension DispatchIO : @unchecked Sendable {}
extension DispatchPredicate : @unchecked Sendable {}
extension DispatchQoS : @unchecked Sendable {}
extension DispatchSemaphore : @unchecked Sendable {}
extension DispatchSpecificKey : @unchecked Sendable {}
extension DispatchTime : @unchecked Sendable {}
extension DispatchTimeInterval : @unchecked Sendable {}
extension DispatchWallTime : @unchecked Sendable {}
extension DispatchWorkItemFlags : @unchecked Sendable {}
