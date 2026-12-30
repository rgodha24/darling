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

#import <Vision/VNImageBasedRequest.h>

NS_ASSUME_NONNULL_BEGIN

// Cases and their meaning are Apple documentation (developer.apple.com/documentation/vision/vnrequesttextrecognitionlevel).
// Apple does not publish their raw values; accurate is first, so it is 0 and fast is 1.
typedef NS_ENUM(NSInteger, VNRequestTextRecognitionLevel) {
    VNRequestTextRecognitionLevelAccurate,
    VNRequestTextRecognitionLevelFast,
};

@interface VNRecognizeTextRequest : VNImageBasedRequest

// Apple documentation: VNRecognizeTextRequest customizes the text-recognition request.
@property (nonatomic, assign) VNRequestTextRecognitionLevel recognitionLevel;
@property (nonatomic, assign) BOOL usesLanguageCorrection;
@property (nonatomic, copy) NSArray<NSString *> *recognitionLanguages;
@property (nonatomic, assign) float minimumTextHeight;

- (nullable NSArray<NSString *> *)supportedRecognitionLanguagesAndReturnError:(NSError **)error;

@end

NS_ASSUME_NONNULL_END
