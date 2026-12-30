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

#import <AppKit/AppKitExport.h>
#import <AppKit/AppKitIvarLayout.h>
#import <Foundation/NSObject.h>

typedef NSString *NSSharingServiceName NS_EXTENSIBLE_STRING_ENUM;

APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameAddToIPhoto;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameAddToAperture;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameAddToSafariReadingList;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameComposeEmail;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameComposeMessage;

/* Deprecated */
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostOnFacebook;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostOnLinkedIn;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameSendViaAirDrop;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameCloudSharing;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostOnSinaWeibo;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostOnTencentWeibo;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostOnTwitter;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostImageOnFlickr;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostVideoOnTudou;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostVideoOnVimeo;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNamePostVideoOnYouku;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameUseAsDesktopPicture;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameUseAsFacebookProfileImage;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameUseAsLinkedInProfileImage;
APPKIT_EXPORT NSSharingServiceName const NSSharingServiceNameUseAsTwitterProfileImage;

@class NSImage, NSArray, NSMenu, NSView;
@protocol NSSharingServiceDelegate, NSSharingServicePickerDelegate;

typedef NS_ENUM(NSInteger, NSSharingContentScope) {
    NSSharingContentScopeItem,
    NSSharingContentScopePartial,
    NSSharingContentScopeFull,
};

@interface NSSharingService : NSObject {
    NS_EXTRA_IVARS_BEGIN(NSSharingService)
    NSString *_title;
    NSImage *_image;
    NSImage *_alternateImage;
    NSString *_menuItemTitle;
    id <NSSharingServiceDelegate> _delegate;
#if __BLOCKS__
    void (^_handler)(void);
#else
    id _handler;
#endif /* __BLOCKS__ */
    NS_EXTRA_IVARS_END(NSSharingService)
}

@property (readonly, copy, nonnull) NSString *title;
@property (readonly, retain, nonnull) NSImage *image;
@property (readonly, retain, nullable) NSImage *alternateImage;
@property (copy, nonnull) NSString *menuItemTitle;
@property (assign) id <NSSharingServiceDelegate> delegate;

+ (NSArray<NSSharingService *> *) sharingServicesForItems: (nonnull NSArray *) items;
+ (nullable NSSharingService *) sharingServiceNamed: (nonnull NSSharingServiceName) serviceName;

#if __BLOCKS__
- (nonnull instancetype) initWithTitle: (nonnull NSString *) title image: (nonnull NSImage *) image alternateImage: (nullable NSImage *) alternateImage handler: (void (^)(void)) block;
#endif /* __BLOCKS__ */
- (BOOL) canPerformWithItems: (nullable NSArray *) items;
- (void) performWithItems: (nonnull NSArray *) items;

@end

@interface NSSharingServicePicker : NSObject {
    NS_EXTRA_IVARS_BEGIN(NSSharingServicePicker)
    NSArray *_items;
    id <NSSharingServicePickerDelegate> _delegate;
    NSMenu *_presentedMenu;
    NSUInteger _showGeneration;
    NS_EXTRA_IVARS_END(NSSharingServicePicker)
}

@property (assign) id <NSSharingServicePickerDelegate> delegate;

- (nonnull instancetype) initWithItems: (nonnull NSArray *) items;
- (NSMenu *) menu;
- (void) showRelativeToRect: (NSRect) rect ofView: (nonnull NSView *) view preferredEdge: (NSRectEdge) preferredEdge;
- (void) close;

@end

@protocol NSSharingServiceDelegate <NSObject>

@optional
- (void) sharingService: (nonnull NSSharingService *) sharingService willShareItems: (nonnull NSArray *) items;
- (void) sharingService: (nonnull NSSharingService *) sharingService didFailToShareItems: (nonnull NSArray *) items error: (nonnull NSError *) error;
- (void) sharingService: (nonnull NSSharingService *) sharingService didShareItems: (nonnull NSArray *) items;

@end

@protocol NSSharingServicePickerDelegate <NSObject>

@optional
// ObjC spellings of the Swift names in the NSSharingServicePickerDelegate reference.
- (NSArray<NSSharingService *> *) sharingServicePicker: (nonnull NSSharingServicePicker *) picker
                               sharingServicesForItems: (nonnull NSArray *) items
                               proposedSharingServices: (NSArray<NSSharingService *> *) proposedServices;
- (id <NSSharingServiceDelegate>) sharingServicePicker: (nonnull NSSharingServicePicker *) picker
                             delegateForSharingService: (nonnull NSSharingService *) service;
- (void) sharingServicePicker: (nonnull NSSharingServicePicker *) picker
      didChooseSharingService: (nullable NSSharingService *) service;

@end

// @interface NSItemProvider (NSCloudKitSharing)
// @end
