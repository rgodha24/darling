import Foundation

/// A failure of a test.
public struct XCTIssue {

    public typealias IssueType = XCTIssueReference.IssueType

    public var type: IssueType
    /// A description without the values that vary between runs.
    public var compactDescription: String
    public var detailedDescription: String?
    public var sourceCodeContext: XCTSourceCodeContext
    public var associatedError: Error?
    public var attachments: [XCTAttachment]

    public init(type: IssueType, compactDescription: String, detailedDescription: String? = nil, sourceCodeContext: XCTSourceCodeContext = XCTSourceCodeContext(), associatedError: Error? = nil, attachments: [XCTAttachment] = []) {
        self.type = type
        self.compactDescription = compactDescription
        self.detailedDescription = detailedDescription
        self.sourceCodeContext = sourceCodeContext
        self.associatedError = associatedError
        self.attachments = attachments
    }

    public mutating func add(_ attachment: XCTAttachment) {
        attachments.append(attachment)
    }
}

extension XCTIssue: CustomStringConvertible {
    public var description: String { detailedDescription ?? compactDescription }
}

extension XCTIssue: _ObjectiveCBridgeable {

    public func _bridgeToObjectiveC() -> XCTIssueReference {
        XCTIssueReference(type: type, compactDescription: compactDescription, detailedDescription: detailedDescription, sourceCodeContext: sourceCodeContext, associatedError: associatedError as NSError?, attachments: attachments)
    }

    public static func _forceBridgeFromObjectiveC(_ source: XCTIssueReference, result: inout XCTIssue?) {
        result = _unconditionallyBridgeFromObjectiveC(source)
    }

    public static func _conditionallyBridgeFromObjectiveC(_ source: XCTIssueReference, result: inout XCTIssue?) -> Bool {
        result = _unconditionallyBridgeFromObjectiveC(source)
        return true
    }

    public static func _unconditionallyBridgeFromObjectiveC(_ source: XCTIssueReference?) -> XCTIssue {
        let source = source!
        return XCTIssue(type: source.type, compactDescription: source.compactDescription, detailedDescription: source.detailedDescription, sourceCodeContext: source.sourceCodeContext, associatedError: source.associatedError, attachments: source.attachments)
    }
}
