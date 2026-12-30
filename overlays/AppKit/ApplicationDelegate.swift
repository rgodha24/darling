// Copyright (C) 2026 Lubos Dolezel

import AppKit

extension NSApplicationDelegate {
    /// The entry point of an application whose delegate class has the attribute `@main`.
    ///
    /// As documented, this calls `NSApplicationMain(_:_:)`, so the application gets its delegate from its main nib or
    /// storyboard. https://developer.apple.com/documentation/appkit/nsapplicationdelegate/main()
    @MainActor @preconcurrency
    public static func main() {
        exit(NSApplicationMain(CommandLine.argc, CommandLine.unsafeArgv))
    }
}
