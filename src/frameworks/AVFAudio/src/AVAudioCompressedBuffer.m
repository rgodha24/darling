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

#import <AVFAudio/AVAudioCompressedBuffer.h>
#import <AVFAudio/AVAudioFormat.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

@implementation AVAudioCompressedBuffer

- (instancetype)initWithFormat:(AVAudioFormat *)format packetCapacity:(AVAudioPacketCount)packetCapacity
{
	if (!format)
	{
		[self release];
		return nil;
	}
	const AudioStreamBasicDescription *asbd = format.streamDescription;
	if (asbd->mFormatID == kAudioFormatLinearPCM || asbd->mBytesPerPacket == 0)
	{
		[self release];
		return nil;
	}
	return [self initWithFormat:format packetCapacity:packetCapacity maximumPacketSize:asbd->mBytesPerPacket];
}

- (instancetype)initWithFormat:(AVAudioFormat *)format packetCapacity:(AVAudioPacketCount)packetCapacity
	maximumPacketSize:(NSInteger)maximumPacketSize
{
	if (!(self = [super init]))
		return nil;
	if (!format)
	{
		[self release];
		return nil;
	}
	const AudioStreamBasicDescription *asbd = format.streamDescription;
	if (asbd->mFormatID == kAudioFormatLinearPCM)
		[NSException raise:NSInvalidArgumentException
			format:@"AVAudioCompressedBuffer cannot hold a PCM format"];
	if (maximumPacketSize < 0 ||
		(uint64_t)packetCapacity * (uint64_t)maximumPacketSize > UINT32_MAX)
	{
		[self release];
		return nil;
	}

	const uint32_t capacity = (uint32_t)((uint64_t)packetCapacity * (uint64_t)maximumPacketSize);
	AudioBufferList *list = calloc(1, offsetof(AudioBufferList, mBuffers) + sizeof(AudioBuffer));
	void *data = calloc(1, capacity ? capacity : 1);
	AudioStreamPacketDescription *descriptions = packetCapacity
		? calloc(packetCapacity, sizeof(AudioStreamPacketDescription)) : NULL;
	if (!list || !data || (packetCapacity && !descriptions))
	{
		free(list);
		free(data);
		free(descriptions);
		[self release];
		return nil;
	}

	list->mNumberBuffers = 1;
	list->mBuffers[0].mNumberChannels = asbd->mChannelsPerFrame;
	list->mBuffers[0].mDataByteSize = 0;
	list->mBuffers[0].mData = data;

	_format = [format retain];
	_audioBufferList = list;
	_packetCapacity = packetCapacity;
	_maximumPacketSize = maximumPacketSize;
	_byteLength = 0;
	_packetCount = 0;
	_packetDescriptions = descriptions;
	_data = data;
	return self;
}

- (void)dealloc
{
	free(_packetDescriptions);
	free(_data);
	free(_audioBufferList);
	[super dealloc];
}

- (uint32_t)byteCapacity
{
	return (uint32_t)((uint64_t)_packetCapacity * (uint64_t)_maximumPacketSize);
}

- (uint32_t)byteLength
{
	return _byteLength;
}

- (void)setByteLength:(uint32_t)byteLength
{
	if (byteLength > self.byteCapacity)
		[NSException raise:NSInvalidArgumentException
			format:@"byteLength %u is larger than byteCapacity %u", (unsigned)byteLength, (unsigned)self.byteCapacity];
	_byteLength = byteLength;
	if (_audioBufferList)
		_audioBufferList->mBuffers[0].mDataByteSize = byteLength;
}

- (void *)data
{
	return _data;
}

- (NSInteger)maximumPacketSize
{
	return _maximumPacketSize;
}

- (AVAudioPacketCount)packetCapacity
{
	return _packetCapacity;
}

- (AVAudioPacketCount)packetCount
{
	return _packetCount;
}

- (void)setPacketCount:(AVAudioPacketCount)packetCount
{
	if (packetCount > _packetCapacity)
		[NSException raise:NSInvalidArgumentException
			format:@"packetCount %u is larger than packetCapacity %u", (unsigned)packetCount, (unsigned)_packetCapacity];
	_packetCount = packetCount;
}

- (AudioStreamPacketDescription *)packetDescriptions
{
	return _packetDescriptions;
}

@end
