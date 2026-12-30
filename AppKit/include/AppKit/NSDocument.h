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

#import <AppKit/AppKitIvarLayout.h>
#import <AppKit/NSUserInterfaceValidation.h>
#import <Foundation/Foundation.h>

#import <AppKit/NSNib.h>
#import <AppKit/NSPrintInfo.h>
#import <AppKit/NSUserInterfaceItemIdentification.h>

@class NSWindow, NSWindowController, NSSavePanel, NSMenuItem, NSFileWrapper,
        NSPrintOperation, NSPrintInfo, NSPageLayout, NSView;

typedef NS_ENUM(NSUInteger, NSDocumentChangeType) {
    NSChangeDone,
    NSChangeUndone,
    NSChangeCleared,
    NSChangeReadOtherContents,
    NSChangeAutosaved,
    NSChangeRedone,
    NSChangeDiscardable = 256,
};

typedef NS_ENUM(NSUInteger, NSSaveOperationType) {
    NSSaveOperation,
    NSSaveAsOperation,
    NSSaveToOperation,
    NSAutosaveElsewhereOperation,
    NSAutosaveInPlaceOperation,
    NSAutosaveAsOperation,
    NSAutosaveOperation,
};

// Legacy ObjC ABI (i386): instance size must stay 0x34, Apple's; the ivars
// before the extras sit at Apple's offsets. Add new state to the extra
// struct, never as an ivar.
@interface NSDocument : NSObject <NSFilePresenter> {
    NS_LEGACY_IVAR_PAD(_NSDocumentReserved1, 44)
    NS_EXTRA_IVARS_BEGIN(NSDocument)
        NSMutableArray *_windowControllers;
        NSURL *_fileURL;
        NSString *_fileType;
        NSDate *_fileModificationDate;
        NSString *_lastComponentOfFileName;
        NSURL *_autosavedContentsFileURL;
        NSPrintInfo *_printInfo;
        int _changeCount;
        unsigned _untitledNumber;
        NSUndoManager *_undoManager;
        BOOL _hasUndoManager;
        NSMutableArray *_activeEditors; // registered via NSEditorRegistration
        BOOL _draft;
        BOOL _autosaveScheduled;
        NSString *_displayName;
        BOOL _displayNameReset;
        NSString *_duplicateBaseName; // the name a duplicate's copies are numbered from
        BOOL _removesAutosavedContents; // autosavedContentsFileURL is a temporary file of -duplicateAndReturnError:
        NSOperationQueue *_presenterQueue; // made when first asked for: -presentedItemOperationQueue
    NS_EXTRA_IVARS_END(NSDocument)
}

@property (class, nonatomic, readonly, copy, nonnull) NSArray<NSString *> *readableTypes;
@property (class, nonatomic, readonly, copy, nonnull) NSArray<NSString *> *writableTypes;

+ (BOOL) isNativeType: (nonnull NSString *) type;

- init;
- initWithType: (NSString *) type error: (NSError **) error;
- initWithContentsOfURL: (NSURL *) url
                 ofType: (NSString *) type
                  error: (NSError **) error;
- initForURL: (NSURL *) url
        withContentsOfURL: (NSURL *) contentsURL
                   ofType: (NSString *) type
                    error: (NSError **) error;

@property (nonatomic, copy, nullable) NSURL *autosavedContentsFileURL;
@property (nonatomic, retain, nullable) NSDate *fileModificationDate;
@property (nonatomic, copy, nullable) NSURL *fileURL;
@property (nonatomic, retain, nonnull) NSPrintInfo *printInfo;
@property (nonatomic, copy, nullable) NSString *fileType;
@property(nonatomic) BOOL hasUndoManager;
@property (nonatomic, retain, nullable) NSUndoManager *undoManager;


@property (class, nonatomic, readonly) BOOL autosavesInPlace;
@property (nonatomic, readonly) BOOL hasUnautosavedChanges;
- (void) scheduleAutosaving;
@property (nonatomic, readonly, copy, nullable) NSString *autosavingFileType;

- (void) setLastComponentOfFileName: (NSString *) name;

@property (nonatomic, readonly, copy, nullable) NSNibName windowNibName;
- (void) setWindow: (nullable NSWindow *) window;
- (void) windowControllerDidLoadNib: (nonnull NSWindowController *) controller;
- (void) windowControllerWillLoadNib: (nonnull NSWindowController *) controller;

- (void) showWindows;
- (void) makeWindowControllers;
@property (nonatomic, readonly, copy, nonnull) NSArray<NSWindowController *> *windowControllers;
- (void) addWindowController: (nonnull NSWindowController *) controller;
- (void) removeWindowController: (nonnull NSWindowController *) controller;

@property (nonatomic, copy, null_unspecified) NSString *displayName;
@property (nonatomic, readonly, retain, nullable) NSWindow *windowForSheet;

@property (readonly, getter=isDocumentEdited) BOOL documentEdited;
@property(nonatomic, getter=isDraft) BOOL draft;
- (void) updateChangeCount: (NSDocumentChangeType) changeType;
- (nonnull id) changeCountTokenForSaveOperation: (NSSaveOperationType) saveOperation;
- (void) updateChangeCountWithToken: (nonnull id) changeCountToken
                   forSaveOperation: (NSSaveOperationType) saveOperation;

- (BOOL) readFromData: (nonnull NSData *) data
               ofType: (nonnull NSString *) type
                error: (NSError **) error;
- (BOOL) readFromFileWrapper: (nonnull NSFileWrapper *) fileWrapper
                      ofType: (nonnull NSString *) type
                       error: (NSError **) error;
- (BOOL) readFromURL: (nonnull NSURL *) url
              ofType: (nonnull NSString *) type
               error: (NSError **) error;
- (BOOL) revertToContentsOfURL: (nonnull NSURL *) ul
                        ofType: (nonnull NSString *) type
                         error: (NSError **) error;

- (nullable NSData *) dataOfType: (nonnull NSString *) type error: (NSError **) error;
- (nullable NSFileWrapper *) fileWrapperOfType: (nonnull NSString *) type
                                error: (NSError **) error;

- (BOOL) writeToURL: (nonnull NSURL *) url
             ofType: (nonnull NSString *) type
              error: (NSError **) error;
- (BOOL) writeToURL: (nonnull NSURL *) url
                     ofType: (nonnull NSString *) type
           forSaveOperation: (NSSaveOperationType) operation
        originalContentsURL: (nullable NSURL *) contentsURL
                      error: (NSError **) error;
- (BOOL) writeSafelyToURL: (nonnull NSURL *) url
                   ofType: (nonnull NSString *) type
         forSaveOperation: (NSSaveOperationType) operation
                    error: (NSError **) error;
- (nullable NSDictionary<NSString *, id> *) fileAttributesToWriteToURL: (nonnull NSURL *) url
                                       ofType: (nonnull NSString *) type
                             forSaveOperation: (NSSaveOperationType) operation
                          originalContentsURL: (nullable NSURL *) contentsURL
                                        error: (NSError **) error;

@property (nonatomic, readonly) BOOL keepBackupFile;

- (void) autosaveDocumentWithDelegate: delegate
                  didAutosaveSelector: (SEL) selector
                          contextInfo: (void *) info;

- (nonnull NSError *) willPresentError: (nonnull NSError *) error;
- (BOOL) presentError: (nonnull NSError *) error;
- (void) presentError: (NSError *) error
            modalForWindow: (NSWindow *) window
                  delegate: delegate
        didPresentSelector: (SEL) selector
               contextInfo: (void *) info;

- (nonnull NSArray<NSString *> *) writableTypesForSaveOperation: (NSSaveOperationType) operation;
// The extension to append to a base file name for a type: the preferred
// extension when the type is a content type identifier, otherwise the first
// extension -[NSDocumentController fileExtensionsFromType:] lists. nil when
// there is none.
- (nullable NSString *) fileNameExtensionForType: (nonnull NSString *) typeName
                          saveOperation: (NSSaveOperationType) saveOperation;
@property (nonatomic, readonly) BOOL shouldRunSavePanelWithAccessoryView;
- (BOOL) prepareSavePanel: (nonnull NSSavePanel *) panel;
@property (nonatomic, readonly) BOOL fileNameExtensionWasHiddenInLastRunSavePanel;
@property (nonatomic, readonly, copy, nullable) NSString *fileTypeFromLastRunSavePanel;
- (void) runModalSavePanelForSaveOperation: (NSSaveOperationType) operation
                                  delegate: delegate
                           didSaveSelector: (SEL) selector
                               contextInfo: (void *) info;
- (void) saveDocumentWithDelegate: delegate
                  didSaveSelector: (SEL) selector
                      contextInfo: (void *) info;
- (BOOL) saveToURL: (NSURL *) url
                  ofType: (NSString *) type
        forSaveOperation: (NSSaveOperationType) operation
                   error: (NSError **) error;
- (void) saveToURL: (NSURL *) url
                  ofType: (NSString *) type
        forSaveOperation: (NSSaveOperationType) operation
                delegate: delegate
         didSaveSelector: (SEL) selector
             contextInfo: (void *) info;

- (BOOL) preparePageLayout: (nonnull NSPageLayout *) pageLayout;
- (BOOL) shouldChangePrintInfo: (nonnull NSPrintInfo *) printInfo;
- (void) runModalPageLayoutWithPrintInfo: (NSPrintInfo *) printInfo
                                delegate: delegate
                          didRunSelector: (SEL) selector
                             contextInfo: (void *) info;
- (void) runModalPrintOperation: (NSPrintOperation *) printOperation
                       delegate: delegate
                 didRunSelector: (SEL) selector
                    contextInfo: (void *) info;
- (nullable NSPrintOperation *) printOperationWithSettings: (nonnull NSDictionary<NSPrintInfoAttributeKey, id> *) settings
                                            error: (NSError **) error;
- (void) printDocumentWithSettings: (NSDictionary *) settings
                    showPrintPanel: (BOOL) showPanel
                          delegate: delegate
                  didPrintSelector: (SEL) selector
                       contextInfo: (void *) info;

- (void) close;
- (void) canCloseDocumentWithDelegate: delegate
                  shouldCloseSelector: (SEL) selector
                          contextInfo: (void *) info;
- (void) shouldCloseWindowController: (NSWindowController *) controller
                            delegate: delegate
                 shouldCloseSelector: (SEL) selector
                         contextInfo: (void *) info;

// Creates a new, unsaved document with the same contents, named after the
// receiver, added to the document controller. Returns nil with an error when
// the contents cannot be written or read back.
- (nullable NSDocument *) duplicateAndReturnError: (NSError **) outError;
- (void) duplicateDocumentWithDelegate: delegate
                  didDuplicateSelector: (SEL) selector
                           contextInfo: (void *) info;
- (void) duplicateDocument: sender;

// The default has no document-specific reason to refuse: YES, without an error.
- (BOOL) checkAutosavingSafetyAndReturnError: (NSError **) outError;

- (void) revertDocumentToSaved: sender;
- (void) saveDocument: sender;
- (void) saveDocumentAs: sender;
- (void) saveDocumentTo: sender;
- (void) printDocument: sender;
- (void) runPageLayout: sender;

- (BOOL) validateUserInterfaceItem: (nonnull id<NSValidatedUserInterfaceItem>) item;

- (void) objectDidBeginEditing: editor;
- (void) objectDidEndEditing: editor;

// deprecated

- (BOOL) validateMenuItem: (NSMenuItem *) item;
- (BOOL) canCloseDocument;
- (NSData *) dataRepresentationOfType: (NSString *) type;
- (NSDictionary *) fileAttributesToWriteToFile: (NSString *) path
                                        ofType: (NSString *) type
                                 saveOperation: (NSSaveOperationType) operation;
@property(nonatomic, copy) NSString *fileName;
- (NSString *) fileNameFromRunningSavePanelForSaveOperation:
        (NSSaveOperationType) operation;
- (NSFileWrapper *) fileWrapperRepresentationOfType: (NSString *) type;
- initWithContentsOfFile: (NSString *) path ofType: (NSString *) type;
- (id) initWithContentsOfURL: (NSURL *) url ofType: (NSString *) type;
- (BOOL) loadDataRepresentation: (NSData *) data ofType: (NSString *) type;
- (BOOL) loadFileWrapperRepresentation: (NSFileWrapper *) wrapper
                                ofType: (NSString *) type;
- (void) printShowingPrintPanel: (BOOL) flag;
- (BOOL) readFromFile: (NSString *) path ofType: (NSString *) type;
- (BOOL) readFromURL: (NSURL *) url ofType: (NSString *) type;
- (BOOL) revertToSavedFromFile: (NSString *) path ofType: (NSString *) type;
- (BOOL) revertToSavedFromURL: (NSURL *) url ofType: (NSString *) type;
- (int) runModalSavePanel: (NSSavePanel *) savePanel
        withAccessoryView: (NSView *) accessoryView;
- (int) runModalPageLayoutWithPrintInfo: (NSPrintInfo *) printInfo;
- (void) saveToFile: (NSString *) path
          saveOperation: (NSSaveOperationType) operation
               delegate: delegate
        didSaveSelector: (SEL) selector
            contextInfo: (void *) info;
- (BOOL) shouldCloseWindowController: (NSWindowController *) controller;
- (BOOL) writeToFile: (NSString *) path ofType: (NSString *) type;
- (BOOL) writeToFile: (NSString *) path
               ofType: (NSString *) type
         originalFile: (NSString *) original
        saveOperation: (NSSaveOperationType) operation;
- (BOOL) writeToURL: (NSURL *) url ofType: (NSString *) type;
- (BOOL) writeWithBackupToFile: (NSString *) path
                        ofType: (NSString *) type
                 saveOperation: (NSSaveOperationType) operation;

#if __BLOCKS__
- (void)saveToURL: (nonnull NSURL *) url 
           ofType: (nonnull NSString *) typeName 
 forSaveOperation: (NSSaveOperationType) saveOperation 
completionHandler: (void (^)(NSError *errorOrNil)) completionHandler;
#endif /* __BLOCKS__ */

#if __BLOCKS__
- (void)autosaveWithImplicitCancellability: (BOOL) autosavingIsImplicitlyCancellable 
                         completionHandler: (void (^)(NSError *errorOrNil)) completionHandler;
#endif /* __BLOCKS__ */

// Cocotron has no asynchronous file access: the block runs at once on the
// calling thread, which also covers a nested call.
#if __BLOCKS__
- (void) performSynchronousFileAccessUsingBlock: (void (NS_NOESCAPE ^)(void)) block;
#endif /* __BLOCKS__ */

// Cocotron has no document activity queue: each block runs at once on the
// calling thread, and completion handlers passed to it do nothing.
#if __BLOCKS__
- (void) continueActivityUsingBlock: (void (^)(void)) block;
#endif /* __BLOCKS__ */
#if __BLOCKS__
- (void) performActivityWithSynchronousWaiting: (BOOL) waitSynchronously
                                    usingBlock: (void (^)(void (^activityCompletionHandler)(void))) block;
#endif /* __BLOCKS__ */
#if __BLOCKS__
- (void) performAsynchronousFileAccessUsingBlock: (void (^)(void (^fileAccessCompletionHandler)(void))) block;
#endif /* __BLOCKS__ */

// Saving is synchronous, so there is currently no blocked interaction to resume.
- (void) unblockUserInteraction;
// Enqueues work on the main queue; this does not implement document activity
// serialization or interruption of a blocked activity.
#if __BLOCKS__
- (void) continueAsynchronousWorkOnMainThreadUsingBlock: (void (^)(void)) block;
#endif /* __BLOCKS__ */

// Does nothing: there are no document versions to browse.
- (void) browseDocumentVersions: (nullable id) sender;
// Does nothing: Cocotron doesn't restore state.
- (void) invalidateRestorableState;

// State restoration: nothing is saved, so the encode/restore hooks do nothing.
@property (class, readonly, copy, nonnull) NSArray<NSString *> *restorableStateKeyPaths;
- (void) encodeRestorableStateWithCoder: (nonnull NSCoder *) coder;
- (void) encodeRestorableStateWithCoder: (nonnull NSCoder *) coder backgroundQueue: (nonnull NSOperationQueue *) queue;
- (void) restoreStateWithCoder: (nonnull NSCoder *) coder;
// Calls the handler with the document window whose identifier matches, or nil and an error.
#if __BLOCKS__
- (void) restoreDocumentWindowWithIdentifier: (nonnull NSUserInterfaceItemIdentifier) identifier
                                       state: (nonnull NSCoder *) state
                           completionHandler: (void (^)(NSWindow *window, NSError *error)) completionHandler;
#endif /* __BLOCKS__ */

@end

@interface NSDocument (NSDocumentDocumented)

@property (readonly, getter=isInViewingMode) BOOL inViewingMode;

@end

@interface NSDocument (NSDocumentViewingAndSaveType)
// Always NO: there are no document versions to view.
// Private AppKit action of the save panel's file format pop-up. Does nothing:
// Cocotron's save panel has no such pop-up.
- (void) changeSaveType: (id) sender;
@end
