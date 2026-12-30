/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Darling is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

FOUNDATION_EXPORT NSString *const NSAppleScriptErrorMessage;
FOUNDATION_EXPORT NSString *const NSAppleScriptErrorNumber;
FOUNDATION_EXPORT NSString *const NSAppleScriptErrorAppName;
FOUNDATION_EXPORT NSString *const NSAppleScriptErrorBriefMessage;
FOUNDATION_EXPORT NSString *const NSAppleScriptErrorRange;

@class NSURL, NSDictionary, NSAppleEventDescriptor;

@interface NSAppleScript : NSObject<NSCopying> {
    NSString *_source;
    NSURL *_url;
    // the script in the generic scripting component, 0 until compiled or loaded
    unsigned long _scriptID;
}

- (nullable instancetype)initWithSource:(nonnull NSString *)source;
- (nullable instancetype)initWithContentsOfURL:(nonnull NSURL *)url error:(NSDictionary **)errorInfo;
@property (nonatomic, readonly, copy, nullable) NSString *source;
@property (readonly, getter=isCompiled) BOOL compiled;
- (BOOL)compileAndReturnError:(NSDictionary **)errorInfo;
- (nonnull NSAppleEventDescriptor *)executeAndReturnError:(NSDictionary **)errorInfo;
- (nonnull NSAppleEventDescriptor *)executeAppleEvent:(nonnull NSAppleEventDescriptor *)event error:(NSDictionary **)errorInfo;

@end
