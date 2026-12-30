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
@class NSXMLNode;

@class NSXMLDTDNode, NSURL, NSData, NSMutableArray;

@interface NSXMLDTD : NSXMLNode {
    NSString *_publicID;
    NSString *_systemID;
    NSMutableArray *_dtdChildren;
}

+ (nullable NSXMLDTDNode *) predefinedEntityDeclarationForName: (nonnull NSString *) name;

- (instancetype) initWithData: (nonnull NSData *) data
                      options: (NSXMLNodeOptions) options
                        error: (NSError **) error;
- (instancetype) initWithContentsOfURL: (nonnull NSURL *) url
                               options: (NSXMLNodeOptions) options
                                 error: (NSError **) error;

@property (nonatomic, copy, nullable) NSString *publicID;
@property (nonatomic, copy, nullable) NSString *systemID;

- (nullable NSXMLDTDNode *) attributeDeclarationForName: (nonnull NSString *) attributeName
                                   elementName: (nonnull NSString *) elementName;
- (nullable NSXMLDTDNode *) elementDeclarationForName: (nonnull NSString *) name;
- (nullable NSXMLDTDNode *) entityDeclarationForName: (nonnull NSString *) name;
- (nullable NSXMLDTDNode *) notationDeclarationForName: (nonnull NSString *) name;


- (void) setChildren: (nullable NSArray<NSXMLNode *> *) children;

- (void) addChild: (nonnull NSXMLNode *) node;
- (void) insertChild: (nonnull NSXMLNode *) child atIndex: (NSUInteger) index;
- (void) insertChildren: (nonnull NSArray<NSXMLNode *> *) children atIndex: (NSUInteger) index;
- (void) removeChildAtIndex: (NSUInteger) index;
- (void) replaceChildAtIndex: (NSUInteger) index withNode: (nonnull NSXMLNode *) node;

@end
