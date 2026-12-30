/*
 This file is part of Darling.

 Copyright (C) 2025-2026 Darling Developers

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

#ifndef AVFAUDIO_AVAUDIOCONVERTER_H
#define AVFAUDIO_AVAUDIOCONVERTER_H

#import <Foundation/Foundation.h>
#import <AVFAudio/AVAudioTypes.h>
#import <AVFAudio/AVAudioFormat.h>
#import <AVFAudio/AVAudioBuffer.h>
#import <AVFAudio/AVAudioPCMBuffer.h>

@class AVAudioCompressedBuffer;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, AVAudioConverterPrimeMethod) {
	AVAudioConverterPrimeMethod_Pre,
	AVAudioConverterPrimeMethod_Normal,
	AVAudioConverterPrimeMethod_None
};

typedef struct AVAudioConverterPrimeInfo {
	AVAudioFrameCount leadingFrames;
	AVAudioFrameCount trailingFrames;
} AVAudioConverterPrimeInfo;

typedef NS_ENUM(NSInteger, AVAudioConverterInputStatus) {
	AVAudioConverterInputStatus_HaveData,
	AVAudioConverterInputStatus_NoDataNow,
	AVAudioConverterInputStatus_EndOfStream
};

typedef NS_ENUM(NSInteger, AVAudioConverterOutputStatus) {
	AVAudioConverterOutputStatus_HaveData,
	AVAudioConverterOutputStatus_InputRanDry,
	AVAudioConverterOutputStatus_EndOfStream,
	AVAudioConverterOutputStatus_Error
};

typedef AVAudioBuffer * _Nullable (^AVAudioConverterInputBlock)(AVAudioPacketCount inNumberOfPackets,
	AVAudioConverterInputStatus *outStatus);

@interface AVAudioConverter : NSObject
{
@private
	void *_impl;
}

- (nullable instancetype)initFromFormat:(AVAudioFormat *)fromFormat toFormat:(AVAudioFormat *)toFormat;

- (AVAudioConverterOutputStatus)convertToBuffer:(AVAudioBuffer *)outputBuffer error:(NSError **)outError
	withInputFromBlock:(AVAudioConverterInputBlock)inputBlock;
- (BOOL)convertToBuffer:(AVAudioPCMBuffer *)outputBuffer fromBuffer:(const AVAudioPCMBuffer *)inputBuffer
	error:(NSError **)outError;

- (void)reset;

@property (nonatomic, retain) NSArray<NSNumber *> *channelMap;
@property (nonatomic) BOOL dither;
@property (nonatomic) BOOL downmix;
@property (nonatomic, readonly) AVAudioFormat *inputFormat;
@property (nonatomic, readonly) AVAudioFormat *outputFormat;
@property (nonatomic, retain, nullable) NSData *magicCookie;
@property (nonatomic, readonly) NSInteger maximumOutputPacketSize;
@property (nonatomic, readonly, nullable) NSArray<NSNumber *> *applicableEncodeBitRates;
@property (nonatomic, readonly, nullable) NSArray<NSNumber *> *availableEncodeBitRates;
@property (nonatomic, readonly, nullable) NSArray<NSNumber *> *availableEncodeChannelLayoutTags;
@property (nonatomic) NSInteger bitRate;
@property (nonatomic, retain, nullable) NSString *bitRateStrategy;
@property (nonatomic) NSInteger sampleRateConverterQuality;
@property (nonatomic, retain, nullable) NSString *sampleRateConverterAlgorithm;
@property (nonatomic, readonly, nullable) NSArray<NSNumber *> *applicableEncodeSampleRates;
@property (nonatomic, readonly, nullable) NSArray<NSNumber *> *availableEncodeSampleRates;
@property (nonatomic) AVAudioConverterPrimeInfo primeInfo;
@property (nonatomic) AVAudioConverterPrimeMethod primeMethod;
@property (nonatomic) NSInteger audioSyncPacketFrequency;

@end

NS_ASSUME_NONNULL_END

#endif
