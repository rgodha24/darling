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

#import <AVFAudio/AVAudioConverter.h>
#import <AVFAudio/AVAudioCompressedBuffer.h>
#import <AVFAudio/AVAudioPCMBuffer.h>
#import <AudioToolbox/AudioToolbox.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct AVAudioConverterImpl {
	AudioConverterRef converter;
	AVAudioFormat *inputFormat;
	AVAudioFormat *outputFormat;
	NSArray<NSNumber *> *channelMap;
	NSData *magicCookie;
	NSString *bitRateStrategy;
	NSString *sampleRateConverterAlgorithm;
	BOOL dither;
	BOOL downmix;
	NSInteger bitRate;
	NSInteger sampleRateConverterQuality;
	AVAudioConverterPrimeMethod primeMethod;
	AVAudioConverterPrimeInfo primeInfo;
	NSInteger audioSyncPacketFrequency;
} AVAudioConverterImpl;

static void AVAudioConverterSetError(NSError **outError, OSStatus status)
{
	if (outError)
		*outError = [NSError errorWithDomain:NSOSStatusErrorDomain code:status userInfo:nil];
}

#define AVAudioConverterNoDataNow ((OSStatus)0x6e6f646e)

typedef struct AVAudioConverterInputContext {
	AVAudioConverterInputBlock block;
	AVAudioConverterImpl *impl;
	AVAudioBuffer *buffer;
	BOOL noDataNow;
	BOOL endOfStream;
	BOOL failed;
	OSStatus error;
} AVAudioConverterInputContext;

static UInt32 AVAudioConverterPacketsInBuffer(AVAudioBuffer *buffer, const AudioStreamBasicDescription *asbd)
{
	if (!buffer)
		return 0;
	if ([buffer isKindOfClass:[AVAudioPCMBuffer class]])
		return [(AVAudioPCMBuffer *)buffer frameLength];
	if ([buffer isKindOfClass:[AVAudioCompressedBuffer class]])
		return [(AVAudioCompressedBuffer *)buffer packetCount];
	const AudioBufferList *list = buffer.audioBufferList;
	if (!list || list->mNumberBuffers == 0)
		return 0;
	if (asbd->mFormatID == kAudioFormatLinearPCM)
		return asbd->mBytesPerFrame ? list->mBuffers[0].mDataByteSize / asbd->mBytesPerFrame : 0;
	if (asbd->mBytesPerPacket)
		return list->mBuffers[0].mDataByteSize / asbd->mBytesPerPacket;
	return 0;
}

static OSStatus AVAudioConverterInputProc(AudioConverterRef converter, UInt32 *ioNumberDataPackets,
	AudioBufferList *ioData, AudioStreamPacketDescription **outDataPacketDescription, void *userData)
{
	AVAudioConverterInputContext *context = userData;
	if (outDataPacketDescription)
		*outDataPacketDescription = NULL;
	if (context->buffer)
	{
		[context->buffer release];
		context->buffer = nil;
	}

	AVAudioConverterInputStatus status = AVAudioConverterInputStatus_HaveData;
	AVAudioBuffer *buffer = context->block(*ioNumberDataPackets, &status);
	if (status == AVAudioConverterInputStatus_NoDataNow)
	{
		context->noDataNow = YES;
		*ioNumberDataPackets = 0;
		return AVAudioConverterNoDataNow;
	}
	if (status == AVAudioConverterInputStatus_EndOfStream || !buffer)
	{
		context->endOfStream = YES;
		*ioNumberDataPackets = 0;
		return noErr;
	}
	if (status != AVAudioConverterInputStatus_HaveData)
	{
		context->failed = YES;
		context->error = paramErr;
		*ioNumberDataPackets = 0;
		return paramErr;
	}

	const AudioBufferList *source = buffer.audioBufferList;
	const AudioStreamBasicDescription *asbd = context->impl->inputFormat.streamDescription;
	if (!source || source->mNumberBuffers == 0)
	{
		context->failed = YES;
		context->error = paramErr;
		*ioNumberDataPackets = 0;
		return paramErr;
	}

	const UInt32 supplied = AVAudioConverterPacketsInBuffer(buffer, asbd);
	if (supplied == 0)
	{
		context->endOfStream = YES;
		*ioNumberDataPackets = 0;
		return noErr;
	}

	context->buffer = [buffer retain];
	if (ioData->mNumberBuffers > source->mNumberBuffers)
		ioData->mNumberBuffers = source->mNumberBuffers;
	for (UInt32 i = 0; i < ioData->mNumberBuffers; i++)
	{
		ioData->mBuffers[i].mNumberChannels = source->mBuffers[i].mNumberChannels;
		ioData->mBuffers[i].mDataByteSize = source->mBuffers[i].mDataByteSize;
		ioData->mBuffers[i].mData = source->mBuffers[i].mData;
	}
	*ioNumberDataPackets = supplied;
	return noErr;
}

@implementation AVAudioConverter

- (instancetype)initFromFormat:(AVAudioFormat *)fromFormat toFormat:(AVAudioFormat *)toFormat
{
	if (!(self = [super init]))
		return nil;
	if (!fromFormat || !toFormat)
	{
		[self release];
		return nil;
	}

	AVAudioConverterImpl *impl = calloc(1, sizeof(*impl));
	if (!impl)
	{
		[self release];
		return nil;
	}

	AudioConverterRef converter = NULL;
	OSStatus status = AudioConverterNew(fromFormat.streamDescription, toFormat.streamDescription, &converter);
	if (status != noErr || !converter)
	{
		free(impl);
		[self release];
		return nil;
	}

	impl->converter = converter;
	impl->inputFormat = [fromFormat retain];
	impl->outputFormat = [toFormat retain];

	UInt32 value = 0;
	UInt32 size = sizeof(value);
	if (AudioConverterGetProperty(converter, kAudioConverterEncodeBitRate, &size, &value) == noErr)
		impl->bitRate = value;
	size = sizeof(value);
	if (AudioConverterGetProperty(converter, kAudioConverterSampleRateConverterQuality, &size, &value) == noErr)
		impl->sampleRateConverterQuality = value;
	size = sizeof(value);
	if (AudioConverterGetProperty(converter, kAudioConverterPrimeMethod, &size, &value) == noErr)
		impl->primeMethod = (AVAudioConverterPrimeMethod)value;
	AudioConverterPrimeInfo primeInfo = {};
	size = sizeof(primeInfo);
	if (AudioConverterGetProperty(converter, kAudioConverterPrimeInfo, &size, &primeInfo) == noErr)
	{
		impl->primeInfo.leadingFrames = primeInfo.leadingFrames;
		impl->primeInfo.trailingFrames = primeInfo.trailingFrames;
	}

	_impl = impl;
	return self;
}

- (void)dealloc
{
	AVAudioConverterImpl *impl = _impl;
	_impl = NULL;
	if (impl)
	{
		if (impl->converter)
			AudioConverterDispose(impl->converter);
		[impl->inputFormat release];
		[impl->outputFormat release];
		[impl->channelMap release];
		[impl->magicCookie release];
		[impl->bitRateStrategy release];
		[impl->sampleRateConverterAlgorithm release];
		free(impl);
	}
	[super dealloc];
}

- (AVAudioFormat *)inputFormat
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->inputFormat : nil;
}

- (AVAudioFormat *)outputFormat
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->outputFormat : nil;
}

- (NSArray<NSNumber *> *)channelMap
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? [[impl->channelMap retain] autorelease] : nil;
}

- (void)setChannelMap:(NSArray<NSNumber *> *)channelMap
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	[channelMap retain];
	[impl->channelMap release];
	impl->channelMap = channelMap;
	if (!channelMap)
		return;
	NSUInteger count = [channelMap count];
	if (count == 0)
		return;
	SInt32 *map = calloc(count, sizeof(SInt32));
	if (!map)
		return;
	for (NSUInteger i = 0; i < count; i++)
		map[i] = [[channelMap objectAtIndex:i] intValue];
	AudioConverterSetProperty(impl->converter, kAudioConverterChannelMap, count * sizeof(SInt32), map);
	free(map);
}

- (BOOL)dither
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->dither : NO;
}

- (void)setDither:(BOOL)dither
{
	AVAudioConverterImpl *impl = _impl;
	if (impl)
		impl->dither = dither;
}

- (BOOL)downmix
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->downmix : NO;
}

- (void)setDownmix:(BOOL)downmix
{
	AVAudioConverterImpl *impl = _impl;
	if (impl)
		impl->downmix = downmix;
}

- (NSData *)magicCookie
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? [[impl->magicCookie retain] autorelease] : nil;
}

- (void)setMagicCookie:(NSData *)magicCookie
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	[magicCookie retain];
	[impl->magicCookie release];
	impl->magicCookie = magicCookie;
	if (!magicCookie)
		return;
	const AudioStreamBasicDescription *input = impl->inputFormat.streamDescription;
	AudioConverterPropertyID property = input->mFormatID == kAudioFormatLinearPCM
		? kAudioConverterCompressionMagicCookie : kAudioConverterDecompressionMagicCookie;
	AudioConverterSetProperty(impl->converter, property, (UInt32)[magicCookie length], [magicCookie bytes]);
}

- (NSInteger)maximumOutputPacketSize
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return 0;
	UInt32 value = 0;
	UInt32 size = sizeof(value);
	if (AudioConverterGetProperty(impl->converter, kAudioConverterPropertyMaximumOutputPacketSize, &size, &value) == noErr)
		return value;
	return 0;
}

- (NSInteger)bitRate
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->bitRate : 0;
}

- (void)setBitRate:(NSInteger)bitRate
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	impl->bitRate = bitRate;
	UInt32 value = bitRate > 0 ? (UInt32)bitRate : 0;
	AudioConverterSetProperty(impl->converter, kAudioConverterEncodeBitRate, sizeof(value), &value);
}

- (NSString *)bitRateStrategy
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? [[impl->bitRateStrategy retain] autorelease] : nil;
}

- (void)setBitRateStrategy:(NSString *)bitRateStrategy
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	[bitRateStrategy retain];
	[impl->bitRateStrategy release];
	impl->bitRateStrategy = bitRateStrategy;
}

- (NSInteger)sampleRateConverterQuality
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->sampleRateConverterQuality : 0;
}

- (void)setSampleRateConverterQuality:(NSInteger)quality
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	impl->sampleRateConverterQuality = quality;
	UInt32 value = quality > 0 ? (UInt32)quality : 0;
	AudioConverterSetProperty(impl->converter, kAudioConverterSampleRateConverterQuality, sizeof(value), &value);
}

- (NSString *)sampleRateConverterAlgorithm
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? [[impl->sampleRateConverterAlgorithm retain] autorelease] : nil;
}

- (void)setSampleRateConverterAlgorithm:(NSString *)algorithm
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	[algorithm retain];
	[impl->sampleRateConverterAlgorithm release];
	impl->sampleRateConverterAlgorithm = algorithm;
}

- (AVAudioConverterPrimeMethod)primeMethod
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->primeMethod : AVAudioConverterPrimeMethod_Pre;
}

- (void)setPrimeMethod:(AVAudioConverterPrimeMethod)primeMethod
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	impl->primeMethod = primeMethod;
	UInt32 value = (UInt32)primeMethod;
	AudioConverterSetProperty(impl->converter, kAudioConverterPrimeMethod, sizeof(value), &value);
}

- (AVAudioConverterPrimeInfo)primeInfo
{
	AVAudioConverterImpl *impl = _impl;
	AVAudioConverterPrimeInfo info = {};
	if (impl)
		info = impl->primeInfo;
	return info;
}

- (void)setPrimeInfo:(AVAudioConverterPrimeInfo)primeInfo
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl)
		return;
	impl->primeInfo = primeInfo;
	AudioConverterPrimeInfo info = { primeInfo.leadingFrames, primeInfo.trailingFrames };
	AudioConverterSetProperty(impl->converter, kAudioConverterPrimeInfo, sizeof(info), &info);
}

- (NSInteger)audioSyncPacketFrequency
{
	AVAudioConverterImpl *impl = _impl;
	return impl ? impl->audioSyncPacketFrequency : 0;
}

- (void)setAudioSyncPacketFrequency:(NSInteger)frequency
{
	AVAudioConverterImpl *impl = _impl;
	if (impl)
		impl->audioSyncPacketFrequency = frequency;
}

- (NSArray<NSNumber *> *)applicableEncodeBitRates
{
	return nil;
}

- (NSArray<NSNumber *> *)availableEncodeBitRates
{
	return nil;
}

- (NSArray<NSNumber *> *)availableEncodeChannelLayoutTags
{
	return nil;
}

- (NSArray<NSNumber *> *)applicableEncodeSampleRates
{
	return nil;
}

- (NSArray<NSNumber *> *)availableEncodeSampleRates
{
	return nil;
}

- (void)reset
{
	AVAudioConverterImpl *impl = _impl;
	if (impl && impl->converter)
		AudioConverterReset(impl->converter);
}

- (AVAudioConverterOutputStatus)convertToBuffer:(AVAudioBuffer *)outputBuffer error:(NSError **)outError
	withInputFromBlock:(AVAudioConverterInputBlock)inputBlock
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl || !outputBuffer || !inputBlock)
	{
		AVAudioConverterSetError(outError, paramErr);
		return AVAudioConverterOutputStatus_Error;
	}

	const AudioStreamBasicDescription *outASBD = impl->outputFormat.streamDescription;
	BOOL outputIsPCM = [outputBuffer isKindOfClass:[AVAudioPCMBuffer class]];
	BOOL outputIsCompressed = [outputBuffer isKindOfClass:[AVAudioCompressedBuffer class]];
	if (!outputIsPCM && !outputIsCompressed)
	{
		AVAudioConverterSetError(outError, paramErr);
		return AVAudioConverterOutputStatus_Error;
	}

	AudioBufferList *outputList = [outputBuffer mutableAudioBufferList];
	if (!outputList || outputList->mNumberBuffers == 0)
	{
		AVAudioConverterSetError(outError, paramErr);
		return AVAudioConverterOutputStatus_Error;
	}

	UInt32 capacityPackets;
	if (outputIsPCM)
	{
		AVAudioPCMBuffer *pcm = (AVAudioPCMBuffer *)outputBuffer;
		capacityPackets = pcm.frameCapacity;
		UInt32 total = outputList->mNumberBuffers;
		for (UInt32 i = 0; i < total; i++)
		{
			if (!outputList->mBuffers[i].mData)
			{
				AVAudioConverterSetError(outError, paramErr);
				return AVAudioConverterOutputStatus_Error;
			}
			outputList->mBuffers[i].mDataByteSize = capacityPackets * outASBD->mBytesPerFrame;
		}
	}
	else
	{
		AVAudioCompressedBuffer *compressed = (AVAudioCompressedBuffer *)outputBuffer;
		capacityPackets = compressed.packetCapacity;
		if (!outputList->mBuffers[0].mData)
		{
			AVAudioConverterSetError(outError, paramErr);
			return AVAudioConverterOutputStatus_Error;
		}
		outputList->mBuffers[0].mDataByteSize = compressed.byteCapacity;
	}

	AVAudioConverterInputContext context = {};
	context.block = inputBlock;
	context.impl = impl;

	UInt32 packets = capacityPackets;
	AudioStreamPacketDescription *packetDescriptions = outputIsCompressed
		? ((AVAudioCompressedBuffer *)outputBuffer).packetDescriptions : NULL;
	OSStatus status = AudioConverterFillComplexBuffer(impl->converter, AVAudioConverterInputProc, &context,
		&packets, outputList, packetDescriptions);
	if (context.buffer)
	{
		[context.buffer release];
		context.buffer = nil;
	}

	BOOL noData = context.noDataNow;
	BOOL endOfStream = context.endOfStream;
	BOOL failed = context.failed;
	OSStatus callbackError = context.error;
	if (status == AVAudioConverterNoDataNow && noData)
		status = noErr;
	if (status != noErr || failed)
	{
		AVAudioConverterSetError(outError, failed ? callbackError : status);
		if (outputIsPCM)
			((AVAudioPCMBuffer *)outputBuffer).frameLength = 0;
		else
		{
			((AVAudioCompressedBuffer *)outputBuffer).byteLength = 0;
			((AVAudioCompressedBuffer *)outputBuffer).packetCount = 0;
		}
		return AVAudioConverterOutputStatus_Error;
	}

	if (outputIsPCM)
	{
		AVAudioPCMBuffer *pcm = (AVAudioPCMBuffer *)outputBuffer;
		UInt32 frames = outASBD->mBytesPerFrame ? outputList->mBuffers[0].mDataByteSize / outASBD->mBytesPerFrame : 0;
		if (frames > pcm.frameCapacity)
			frames = pcm.frameCapacity;
		pcm.frameLength = frames;
	}
	else
	{
		AVAudioCompressedBuffer *compressed = (AVAudioCompressedBuffer *)outputBuffer;
		compressed.byteLength = outputList->mBuffers[0].mDataByteSize;
		compressed.packetCount = packets;
	}

	if (noData)
		return AVAudioConverterOutputStatus_InputRanDry;
	if (endOfStream)
		return packets == 0 ? AVAudioConverterOutputStatus_EndOfStream : AVAudioConverterOutputStatus_HaveData;
	return packets >= capacityPackets ? AVAudioConverterOutputStatus_HaveData : AVAudioConverterOutputStatus_InputRanDry;
}

- (BOOL)convertToBuffer:(AVAudioPCMBuffer *)outputBuffer fromBuffer:(const AVAudioPCMBuffer *)inputBuffer
	error:(NSError **)outError
{
	AVAudioConverterImpl *impl = _impl;
	if (!impl || !outputBuffer || !inputBuffer)
	{
		AVAudioConverterSetError(outError, paramErr);
		return NO;
	}
	if (inputBuffer.frameLength > outputBuffer.frameCapacity)
	{
		AVAudioConverterSetError(outError, kAudioConverterErr_InvalidOutputSize);
		return NO;
	}

	const AudioStreamBasicDescription *outASBD = impl->outputFormat.streamDescription;
	AudioBufferList *outputList = [outputBuffer mutableAudioBufferList];
	if (!outputList || outputList->mNumberBuffers == 0)
	{
		AVAudioConverterSetError(outError, paramErr);
		return NO;
	}
	for (UInt32 i = 0; i < outputList->mNumberBuffers; i++)
	{
		if (!outputList->mBuffers[i].mData)
		{
			AVAudioConverterSetError(outError, paramErr);
			return NO;
		}
		outputList->mBuffers[i].mDataByteSize = outputBuffer.frameCapacity * outASBD->mBytesPerFrame;
	}

	OSStatus status = AudioConverterConvertComplexBuffer(impl->converter, inputBuffer.frameLength,
		inputBuffer.audioBufferList, outputList);
	if (status != noErr)
	{
		AVAudioConverterSetError(outError, status);
		return NO;
	}
	UInt32 frames = outASBD->mBytesPerFrame ? outputList->mBuffers[0].mDataByteSize / outASBD->mBytesPerFrame : 0;
	if (frames > outputBuffer.frameCapacity)
		frames = outputBuffer.frameCapacity;
	outputBuffer.frameLength = frames;
	return YES;
}

@end
