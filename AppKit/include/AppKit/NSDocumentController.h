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

#import <AppKit/NSUserInterfaceValidation.h>
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/Foundation.h>

@class NSDocument, NSOpenPanel, NSWindow, NSMenuItem;

// Legacy ObjC ABI (i386): instance size must stay 0x18, Apple's; an
// application's subclass is laid out right after it. New state goes to a
// side structure, never to a larger ivar block.
@interface NSDocumentController : NSObject <NSCoding> {
    NSMutableArray *_documents;
    NSArray *_fileTypes;
    NSTimeInterval _autosavingDelay;
    NS_LEGACY_IVAR_PAD(_NSDocumentControllerReserved1, 4)
}

+ sharedDocumentController;
+ (BOOL) shouldCreateUI;

- init;

@property (nonatomic, readonly, copy, nullable) NSString *defaultType;
@property (nonatomic, readonly, copy, nonnull) NSArray<NSString *> *documentClassNames;
@property (nonatomic) NSTimeInterval autosavingDelay;

- (nullable NSString *) displayNameForType: (nonnull NSString *) type;
- (nullable Class) documentClassForType: (nonnull NSString *) type;
- (NSArray *) fileExtensionsFromType: (NSString *) type;
- (NSString *) typeFromFileExtension: (NSString *) extension;


@property (nonatomic, readonly, copy, nonnull) NSArray<NSDocument *> *documents;
- (void) addDocument: (nonnull NSDocument *) document;
- (void) removeDocument: (nonnull NSDocument *) document;
- documentForURL: (NSURL *) url;
- (id) documentForFileName: (NSString *) fileName;

- currentDocument;
@property (nonatomic, readonly, copy, nullable) NSString *currentDirectory;
@property (nonatomic, readonly) BOOL hasEditedDocuments;
- documentForWindow: (NSWindow *) window;

- (nullable NSString *) typeForContentsOfURL: (nonnull NSURL *) url error: (NSError **) error;

- makeDocumentWithContentsOfFile: (NSString *) path ofType: (NSString *) type;
- makeDocumentWithContentsOfURL: (NSURL *) url
                         ofType: (NSString *) type
                          error: (NSError **) error;
- makeDocumentForURL: (NSURL *) url
        withContentsOfURL: (NSURL *) contentsURL
                   ofType: (NSString *) type
                    error: (NSError **) error;
- makeUntitledDocumentOfType: (NSString *) type;

- openUntitledDocumentOfType: (NSString *) type display: (BOOL) display;
- openUntitledDocumentAndDisplay: (BOOL) display error: (NSError **) error;
- openDocumentWithContentsOfFile: (NSString *) path display: (BOOL) display;
- openDocumentWithContentsOfURL: (NSURL *) url
                        display: (BOOL) display
                          error: (NSError **) error;
// Opens synchronously, then calls the handler.
#if __BLOCKS__
- (void) openDocumentWithContentsOfURL: (nonnull NSURL *) url
                               display: (BOOL) display
                     completionHandler: (void (^)(NSDocument *document, BOOL documentWasAlreadyOpen, NSError *error)) completionHandler;
#endif /* __BLOCKS__ */

- (BOOL) reopenDocumentForURL: (NSURL *) url
            withContentsOfURL: (NSURL *) contentsUL
                        error: (NSError **) error;

- (void) closeAllDocumentsWithDelegate: delegate
                   didCloseAllSelector: (SEL) selector
                           contextInfo: (void *) info;

- (void) reviewUnsavedDocumentsWithAlertTitle: (NSString *) title
                                  cancellable: (BOOL) cancellable
                                     delegate: delegate
                         didReviewAllSelector: (SEL) selector
                                         info: (void *) info;

- (nonnull NSError *) willPresentError: (nonnull NSError *) error;
- (BOOL) presentError: (nonnull NSError *) error;
- (void) presentError: (NSError *) error
            modalForWindow: (NSWindow *) window
                  delegate: delegate
        didPresentSelector: (SEL) selector
               contextInfo: (void *) info;

- (int) runModalOpenPanel: (nonnull NSOpenPanel *) openPanel
                 forTypes: (nullable NSArray<NSString *> *) extensions;
- (NSArray *) fileNamesFromRunningOpenPanel;
- (nullable NSArray<NSURL *> *) URLsFromRunningOpenPanel;
// Presents an open panel for the types of the document types and calls the handler with the
// chosen URLs, or nil. Runs -runModalOpenPanel:forTypes: when only that is overridden.
#if __BLOCKS__
- (void) beginOpenPanelWithCompletionHandler: (void (^)(NSArray<NSURL *> *_Nullable urls)) completionHandler;
#endif /* __BLOCKS__ */
// Shows the (non-modal) panel for the types, which can be content type identifiers or
// extensions, and calls the handler with how it was dismissed. Override to customize the panel.
#if __BLOCKS__
- (void) beginOpenPanel: (nonnull NSOpenPanel *) openPanel
               forTypes: (nullable NSArray<NSString *> *) types
      completionHandler: (void (^)(NSInteger result)) completionHandler;
#endif /* __BLOCKS__ */

@property (nonatomic, readonly, copy, nonnull) NSArray<NSURL *> *recentDocumentURLs;
- (NSArray *) _recentDocumentURLsForKey: (NSString *) key;
@property (nonatomic, readonly) unsigned maximumRecentDocumentCount;
- (void) noteNewRecentDocumentURL: (nonnull NSURL *) url;
- (void) _noteNewRecentDocumentURL: (NSURL *) url forKey: (NSString *) key;
- (void) noteNewRecentDocument: (nonnull NSDocument *) document;
- (void) clearRecentDocuments: sender;

- (void) newDocument: sender;
- (void) openDocument: sender;
- (void) saveAllDocuments: sender;

- (BOOL) validateMenuItem: (NSMenuItem *) item;
- (BOOL) validateUserInterfaceItem: (nonnull id<NSValidatedUserInterfaceItem>) item;
- (BOOL) shouldCreateUI;

// deprecated
- (BOOL) closeAllDocuments;
- (BOOL) reviewUnsavedDocumentsWithAlertTitle: (NSString *) title
                                  cancellable: (BOOL) cancellable;

@end

@interface NSDocumentController (NSDocumentControllerDocumented)

- (nullable NSDocument *)makeUntitledDocumentOfType:(nonnull NSString *)typeName error:(NSError **)outError;

@end

@interface NSDocumentController (NSDocumentDuplication)
// Opens the contents as a new untitled document (added and shown), or returns
// nil with an error. The contents are read into memory, so copying makes no
// difference, and the display name isn't used.
- (nullable NSDocument *) duplicateDocumentWithContentsOfURL: (nonnull NSURL *) url
                                  copying: (BOOL) duplicateByCopying
                              displayName: (nullable NSString *) displayNameOrNil
                                    error: (NSError **) error;
@end
