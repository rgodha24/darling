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
#import <Foundation/NSXMLNodeOptions.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
@class NSXMLNode;

NS_ASSUME_NONNULL_BEGIN

@class NSArray<ObjectType>, NSData, NSDictionary<KeyType, ObjectType>, NSString, NSXMLDTD, NSXMLElement;

@class NSXMLDTD, NSURL, NSData, NSMutableArray<ObjectType>;

typedef NS_ENUM(NSUInteger, NSXMLDocumentContentKind) {
    NSXMLDocumentXMLKind = 0,
    NSXMLDocumentXHTMLKind = 1,
    NSXMLDocumentHTMLKind = 2,
    NSXMLDocumentTextKind = 3,
};

@interface NSXMLDocument : NSXMLNode {
    NSXMLDocumentContentKind _contentKind;
    NSString *_mimeType;
    NSXMLDTD *_dtd;
}

+ (Class) replacementClassForClass: (Class) aClass;

- (instancetype) initWithRootElement: (nullable NSXMLElement *) element;
- (nullable instancetype) initWithXMLString: (NSString *) string
                           options: (NSXMLNodeOptions) options
                             error: (NSError **) error;
- (nullable instancetype) initWithData: (NSData *) data
                      options: (NSXMLNodeOptions) options
                        error: (NSError **) error;
- (nullable instancetype) initWithContentsOfURL: (NSURL *) url
                               options: (NSXMLNodeOptions) options
                                 error: (NSError **) error;

@property () NSXMLDocumentContentKind documentContentKind;
@property (nullable, copy) NSString *version;
@property (nullable, copy) NSString *characterEncoding;
@property (nullable, copy) NSString *MIMEType;
@property (getter=isStandalone) BOOL standalone;
- (nullable NSXMLElement *) rootElement;
@property (nullable, strong) NSXMLDTD *DTD;
@property (nullable, copy) NSString *URI;

- (void) setDocumentContentKind: (NSXMLDocumentContentKind) kind;
- (void) setCharacterEncoding: (nullable NSString *) encoding;
- (void) setVersion: (nullable NSString *) version;
- (void) setMIMEType: (nullable NSString *) mimeType;
- (void) setRootElement: (NSXMLNode *) element;
- (void) setDTD: (nullable NSXMLDTD *) dtd;
- (void) setURI: (nullable NSString *) uri;

- (void) setChildren: (nullable NSArray<NSXMLNode *> *) children;
- (void) addChild: (NSXMLNode *) child;
- (void) insertChild: (NSXMLNode *) child atIndex: (NSUInteger) index;
- (void) insertChildren: (NSArray<NSXMLNode *> *) children atIndex: (NSUInteger) index;
- (void) removeChildAtIndex: (NSUInteger) index;
- (void) replaceChildAtIndex: (NSUInteger) index withNode: (NSXMLNode *) node;

- (BOOL) validateAndReturnError: (NSError **) error;

@property (readonly, copy) NSData *XMLData;
- (NSData *) XMLDataWithOptions: (NSXMLNodeOptions) options;

- (nullable id) objectByApplyingXSLT: (NSData *) xslt
                  arguments: (nullable NSDictionary<NSString *, NSString *> *) arguments
                      error: (NSError **) error;
- (nullable id) objectByApplyingXSLTAtURL: (NSURL *) url
                       arguments: (nullable NSDictionary<NSString *, NSString *> *) arguments
                           error: (NSError **) error;
- (nullable id) objectByApplyingXSLTString: (NSString *) string
                        arguments: (nullable NSDictionary<NSString *, NSString *> *) arguments
                            error: (NSError **) error;

@end

NS_ASSUME_NONNULL_END
