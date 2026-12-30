/*
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <Foundation/NSXMLNodeOptions.h>

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSDictionary<KeyType, ObjectType>, NSString, NSXMLDocument;

@class NSArray<ObjectType>, NSError, NSDictionary<KeyType, ObjectType>, NSXMLElement, NSXMLNode, NSXMLDocument, NSMutableArray<ObjectType>;

typedef NS_ENUM(NSUInteger, NSXMLNodeKind) {
    NSXMLInvalidKind,
    NSXMLDocumentKind,
    NSXMLElementKind,
    NSXMLAttributeKind,
    NSXMLNamespaceKind,
    NSXMLProcessingInstructionKind,
    NSXMLCommentKind,
    NSXMLTextKind,
    NSXMLDTDKind,
    NSXMLEntityDeclarationKind,
    NSXMLAttributeDeclarationKind,
    NSXMLElementDeclarationKind,
    NSXMLNotationDeclarationKind
};


@interface NSXMLNode : NSObject <NSCopying> {
    // the libxml2 node this object stands for
    void *_xmlNode;
    // the object of the topmost node of the tree this node is in; retained only
    // while this object is referenced from outside the tree's registry (see
    // NSXMLNode.m); nil when this node is the topmost one and owns the tree
    NSXMLNode *_treeOwner;
    NSXMLNodeKind _kind;
    // the node options; on 64-bit builds only the low 40 bits, the object bookkeeping of NSXMLNode.m in the high bits
    NSUInteger _options;
}

+ (id) document;
+ (id) documentWithRootElement: (NSXMLElement *) element;

+ (id) elementWithName: (NSString *) name;
+ (id) elementWithName: (NSString *) name
              children: (nullable NSArray<NSXMLNode *> *) children
            attributes: (nullable NSArray<NSXMLNode *> *) attributes;
+ (id) elementWithName: (NSString *) name stringValue: (NSString *) string;
+ (id) elementWithName: (NSString *) name URI: (NSString *) uri;

+ (id) attributeWithName: (NSString *) name stringValue: (NSString *) string;
+ (id) attributeWithName: (NSString *) name
                     URI: (NSString *) uri
             stringValue: (NSString *) string;

+ (id) commentWithStringValue: (NSString *) string;
+ (id) textWithStringValue: (NSString *) string;
+ (id) processingInstructionWithName: (NSString *) name
                         stringValue: (NSString *) string;

+ (nullable id) DTDNodeWithXMLString: (NSString *) string;
+ (id) namespaceWithName: (NSString *) name stringValue: (NSString *) string;
+ (nullable NSXMLNode *) predefinedNamespaceForPrefix: (NSString *) prefix;

+ (nullable NSString *) prefixForName: (NSString *) name;
+ (NSString *) localNameForName: (NSString *) name;

- (instancetype) initWithKind: (NSXMLNodeKind) kind;
- (instancetype) initWithKind: (NSXMLNodeKind) kind
                      options: (NSXMLNodeOptions) options;

@property (readonly) NSUInteger index;
@property (readonly) NSXMLNodeKind kind;
@property (readonly) NSUInteger level;
@property (readonly, nullable, copy) NSString *localName;
@property (nullable, copy) NSString *name;
@property (readonly, nullable, strong) NSXMLNode *nextNode;
@property (readonly, nullable, strong) NSXMLNode *nextSibling;
@property (nullable, copy) NSString *stringValue;
@property (nullable, copy) NSString *URI;
@property (nullable, strong) id objectValue;
@property (readonly, nullable, strong) NSXMLNode *parent;
@property (readonly, nullable, copy) NSString *prefix;
@property (readonly, nullable, strong) NSXMLNode *previousNode;
@property (readonly, nullable, strong) NSXMLNode *previousSibling;
@property (readonly, nullable, strong) NSXMLDocument *rootDocument;

@property (readonly) NSUInteger childCount;
@property (readonly, nullable, copy) NSArray<NSXMLNode *> *children;
- (nullable NSXMLNode *) childAtIndex: (NSUInteger) index;

- (void) setName: (nullable NSString *) name;
- (void) setObjectValue: object;
- (void) setStringValue: (nullable NSString *) string;
- (void) setStringValue: (NSString *) string
        resolvingEntities: (BOOL) resolveEntities;

- (void) detach;
- (nullable NSArray<__kindof NSXMLNode *> *) nodesForXPath: (NSString *) xpath error: (NSError **) error;
- (nullable NSArray *) objectsForXQuery: (NSString *) xquery
                     constants: (nullable NSDictionary<NSString *, id> *) constants
                         error: (NSError **) error;
- (nullable NSArray *) objectsForXQuery: (NSString *) xquery error: (NSError **) error;
@property (readonly, copy) NSString *XMLString;
- (NSString *) XMLStringWithOptions: (NSXMLNodeOptions) options;
@property (readonly, nullable, copy) NSString *XPath;
- (NSString *) canonicalXMLStringPreservingComments: (BOOL) comments;

@end

NS_ASSUME_NONNULL_END
