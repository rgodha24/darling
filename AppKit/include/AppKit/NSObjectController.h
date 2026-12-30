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
#import <AppKit/NSController.h>
#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSUserInterfaceValidation.h>
@class NSString, NSPredicate, NSFetchRequest, NSManagedObjectContext,
        NSMenuItem, NSError, NSArray, NSCountedSet;

@interface NSObjectController : NSController {
    NSString *_objectClassName;
    id _content;
    id _selection;
    BOOL _editable;
    BOOL _automaticallyPreparesContent;
    NSCountedSet *_observedKeys;
    // Legacy ObjC ABI (i386): the pointer to the extras below takes one word of the 12 reserved bytes, so the
    // instance size is unchanged. Add new state to the extras, never as an ivar.
    NS_LEGACY_IVAR_PAD(_NSObjectControllerReserved, 8)
    NS_EXTRA_IVARS_BEGIN(NSObjectController)
        NSManagedObjectContext *_managedObjectContext;
        NSString *_entityName;
        NSPredicate *_fetchPredicate;
        BOOL _usesLazyFetching;
        BOOL _awokeFromNib;
    NS_EXTRA_IVARS_END(NSObjectController)
}
@property (nonatomic, retain, nullable) id content;

@property (nonatomic, readonly, retain, nonnull) id selection;
@property (nonatomic, readonly, copy, nonnull) NSArray *selectedObjects;

- initWithContent: (id) content;

@property (nonatomic, null_unspecified) Class objectClass;
@property (nonatomic, copy, nullable) NSString *entityName;
@property (nonatomic, retain, nullable) NSPredicate *fetchPredicate;
@property (nonatomic, retain, nullable) NSManagedObjectContext *managedObjectContext;
@property (nonatomic) BOOL usesLazyFetching;
@property (getter=isEditable) BOOL editable;
@property (nonatomic) BOOL automaticallyPreparesContent;


//-(void)addObject:object;

- newObject;

@property (nonatomic, readonly) BOOL canAdd;
@property (nonatomic, readonly) BOOL canRemove;
- (void) add: (nullable id) sender;
- (void) fetch: (nullable id) sender;
- (void) remove: (nullable id) sender;
//-(void)removeObject:object;

- (void) prepareContent;

- (NSFetchRequest *) defaultFetchRequest;
- (BOOL) fetchWithRequest: (NSFetchRequest *) fetchRequest
                    merge: (BOOL) merge
                    error: (NSError **) error;

- (BOOL) validateUserInterfaceItem: (nonnull id<NSValidatedUserInterfaceItem>) item;
- (BOOL) validateMenuItem: (NSMenuItem *) menuItem;

@end
