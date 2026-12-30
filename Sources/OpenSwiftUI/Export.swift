@_exported
@_spi(ForOpenSwiftUIOnly)
@_spi(Private)
@_spi(ClarityBoard)
@_spi(Testing)
@_spi(UIFrameworks)
@_spi(RemoteEffects)
@_spi(CustomHoverEffects)
@_spi(DisplayList_ViewSystem)
@_spi(SystemUI)
@_spi(DoNotImport)
public import OpenSwiftUICore
package typealias UniqueID = OpenSwiftUICore.UniqueID

#if canImport(CoreGraphics)
@_exported import CoreGraphics
#endif

#if OPENSWIFTUI_DARLING && os(macOS) && !targetEnvironment(macCatalyst)
// A program that only imports SwiftUI also has AppKit, and with it Foundation.
@_exported import AppKit
@_exported import Foundation
#endif

#if canImport(OpenCombine)
public import OpenCombine
public typealias Published = OpenCombine.Published
public typealias ObservableObject = OpenCombine.ObservableObject
#endif
