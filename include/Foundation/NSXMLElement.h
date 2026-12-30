/* Copyright (c) 2007 Christopher J. W. Lloyd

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

#import <Foundation/NSXMLNode.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
@class NSXMLNode;

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSString, NSXMLNode;

@class NSXMLNode, NSArray<ObjectType>, NSError, NSDictionary<KeyType, ObjectType>, NSMutableDictionary<KeyType, ObjectType>, NSMutableArray<ObjectType>;

@interface NSXMLElement : NSXMLNode <NSCopying>

- (instancetype) initWithName: (NSString *) name;
- (instancetype) initWithName: (NSString *) name
                  stringValue: (nullable NSString *) string;
- (instancetype) initWithName: (NSString *) name URI: (nullable NSString *) uri;
- (nullable instancetype) initWithXMLString: (NSString *) xml error: (NSError **) error;

@property (nullable, copy) NSArray<NSXMLNode *> *attributes;
- (nullable NSXMLNode *) attributeForLocalName: (NSString *) name URI: (nullable NSString *) uri;
- (nullable NSXMLNode *) attributeForName: (NSString *) name;
- (NSArray<NSXMLElement *> *) elementsForLocalName: (NSString *) localName
                               URI: (nullable NSString *) uri;
- (NSArray<NSXMLElement *> *) elementsForName: (NSString *) name;
@property (nullable, copy) NSArray<NSXMLNode *> *namespaces;
- (nullable NSXMLNode *) namespaceForPrefix: (NSString *) prefix;

- (void) setAttributes: (nullable NSArray<NSXMLNode *> *) attributes;
- (void) setAttributesAsDictionary: (NSDictionary *) attributes;
- (void) setAttributesWithDictionary: (NSDictionary<NSString *, NSString *> *) attributes;
- (void) setChildren: (nullable NSArray<NSXMLNode *> *) children;
- (void) setNamespaces: (nullable NSArray<NSXMLNode *> *) namespaces;

- (void) addChild: (NSXMLNode *) child;
- (void) insertChild: (NSXMLNode *) child atIndex: (NSUInteger) index;
- (void) insertChildren: (NSArray<NSXMLNode *> *) children atIndex: (NSUInteger) index;
- (void) removeChildAtIndex: (NSUInteger) index;
- (void) replaceChildAtIndex: (NSUInteger) index withNode: (NSXMLNode *) node;

- (void) addAttribute: (NSXMLNode *) attribute;
- (void) removeAttributeForName: (NSString *) name;

- (void) addNamespace: (NSXMLNode *) aNamespace;
- (void) removeNamespaceForPrefix: (NSString *) prefix;

- (nullable NSXMLNode *) resolveNamespaceForName: (NSString *) name;
- (nullable NSString *) resolvePrefixForNamespaceURI: (NSString *) uri;

- (void) normalizeAdjacentTextNodesPreservingCDATA: (BOOL) preserve;

@end

NS_ASSUME_NONNULL_END
