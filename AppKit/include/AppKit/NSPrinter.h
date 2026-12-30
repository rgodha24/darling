/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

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
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/NSGeometry.h>

typedef NSString *NSPrinterTypeName NS_TYPED_EXTENSIBLE_ENUM;
#import <AppKit/NSGraphics.h>
#import <AppKit/NSPrintInfo.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>

@class NSArray, NSDictionary, NSString;

typedef NS_ENUM(NSUInteger, NSPrinterTableStatus) {
    NSPrinterTableOK = 0,
    NSPrinterTableNotFound = 1,
    NSPrinterTableError = 2,
};

@interface NSPrinter : NSObject {
    NSString *_name;
    NSString *_type;
    NS_LEGACY_IVAR_PAD(_NSPrinterReserved, 36)
}

@property (class, nonatomic, readonly, copy, nonnull) NSArray<NSString *> *printerNames;
@property (class, nonatomic, readonly, copy, nonnull) NSArray<NSPrinterTypeName> *printerTypes;
+ (nullable NSPrinter *) printerWithName: (nonnull NSString *) name;
+ (nullable NSPrinter *) printerWithType: (nonnull NSPrinterTypeName) type;

@property (nonatomic, readonly, copy, nonnull) NSString *name;
@property (nonatomic, readonly, copy, nonnull) NSPrinterTypeName type;
@property (nonatomic, readonly) int languageLevel;

- (NSSize) pageSizeForPaper: (nonnull NSPrinterPaperName) paperName;

@property (nonatomic, readonly, copy, nonnull) NSDictionary<NSDeviceDescriptionKey, id> *deviceDescription;

@end
