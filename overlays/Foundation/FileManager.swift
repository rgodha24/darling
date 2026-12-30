//===----------------------------------------------------------------------===//
//
// This source file is part of the Swift.org open source project
//
// Copyright (c) 2014 - 2017 Apple Inc. and the Swift project authors
// Licensed under Apache License v2.0 with Runtime Library Exception
//
// See https://swift.org/LICENSE.txt for license information
// See https://swift.org/CONTRIBUTORS.txt for the list of Swift project authors
//
//===----------------------------------------------------------------------===//

// From release/5.4 stdlib/public/Darwin/Foundation/FileManager.swift, reduced to enumerator(at:...). Darling has no
// __NSFileManagerEnumeratorAtURL shim, so it calls -enumeratorAtURL:includingPropertiesForKeys:options:errorHandler:
// and bridges the handler's arguments.

@_exported import Foundation // Clang module

extension FileManager {
    @available(macOS 10.6, iOS 4.0, *)
    @nonobjc
    public func replaceItemAt(_ originalItemURL: URL, withItemAt newItemURL: URL,
                              backupItemName: String? = nil,
                              options: FileManager.ItemReplacementOptions = []) throws -> URL? {
        var result: NSURL?
        try replaceItem(at: originalItemURL, withItemAt: newItemURL, backupItemName: backupItemName,
                        options: options, resultingItemURL: &result)
        return result.map { $0 as URL }
    }

    @available(macOS 10.6, iOS 4.0, *)
    @nonobjc
    public func enumerator(at url: URL, includingPropertiesForKeys keys: [URLResourceKey]?,
                           options mask: FileManager.DirectoryEnumerationOptions = FileManager.DirectoryEnumerationOptions(rawValue: 0),
                           errorHandler handler: ((URL, Error) -> Bool)? = nil) -> FileManager.DirectoryEnumerator? {
        // The Objective-C method imports with this method's own signature, so a plain call would call this method.
        typealias EnumeratorAtURL = @convention(c) (
            FileManager, Selector, NSURL, NSArray?, UInt, (@convention(block) (NSURL, NSError) -> Bool)?
        ) -> FileManager.DirectoryEnumerator?
        let selector = Selector(("enumeratorAtURL:includingPropertiesForKeys:options:errorHandler:"))
        let implementation = unsafeBitCast(method(for: selector), to: EnumeratorAtURL.self)
        // Not handler.map: Swift 6.3 gives a block of the wrong representation there.
        var block: (@convention(block) (NSURL, NSError) -> Bool)?
        if let handler {
            block = { url, error in handler(url as URL, error) }
        }
        return implementation(self, selector, url as NSURL, keys.map { $0 as NSArray }, mask.rawValue, block)
    }
}
