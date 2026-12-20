/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#if defined(_COREAUDIO) || defined(_AAUDIO)
#include <math.h>
#include <string.h>

#include <hltypes/hltypesUtil.h>
#include <hltypes/hstream.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "audiosystems/Mixer/Mixer_AudioManager.h"
#include "audiosystems/Mixer/Mixer_Player.h"
#include "Buffer.h"
#include "Utility.h"

#define MIXER_MANAGER ((Mixer_AudioManager*)xal::manager)

namespace xal
{
	// 8 bit is unsigned like in WAV files, the larger sizes are signed
	static inline float _readSample(const unsigned char* data, int bytesPerSample)
	{
		switch (bytesPerSample)
		{
		case 1:
			return ((int)data[0] - 128) * (1.0f / 128.0f);
		case 2:
		{
			int16_t value = 0;
			memcpy(&value, data, sizeof(value));
			return value * (1.0f / 32768.0f);
		}
		case 3:
			return (int32_t)((uint32_t)data[0] << 8 | (uint32_t)data[1] << 16 | (uint32_t)data[2] << 24) * (1.0f / 2147483648.0f);
		case 4:
		{
			int32_t value = 0;
			memcpy(&value, data, sizeof(value));
			return value * (1.0f / 2147483648.0f);
		}
		}
		return 0.0f;
	}

	// adds one stereo frame to the output, interpolated between frame and next by fraction; mono is played on both sides and only the first two of more channels are used
	static inline void _mixFrame(float* output, const unsigned char* frame, const unsigned char* next, float fraction, int channels, int bytesPerSample, float gain)
	{
		float left = _readSample(frame, bytesPerSample);
		float right = (channels > 1 ? _readSample(frame + bytesPerSample, bytesPerSample) : left);
		if (fraction > 0.0f)
		{
			float nextLeft = _readSample(next, bytesPerSample);
			float nextRight = (channels > 1 ? _readSample(next + bytesPerSample, bytesPerSample) : nextLeft);
			left += (nextLeft - left) * fraction;
			right += (nextRight - right) * fraction;
		}
		output[0] += left * gain;
		output[1] += right * gain;
	}

	Mixer_Player::Mixer_Player(Sound* sound) :
		Player(sound)
	{
		if (this->sound->isStreamed())
		{
			this->streamData = new unsigned char[STREAM_BUFFER];
		}
	}

	Mixer_Player::~Mixer_Player()
	{
		// AudioManager calls _stop before destruction, so the Player is normally not mixed anymore
		if (this->playing)
		{
			MIXER_MANAGER->_removeVoice(this);
		}
		if (this->streamData != nullptr)
		{
			delete[] this->streamData;
		}
	}

	void Mixer_Player::_update(float timeDelta)
	{
		Player::_update(timeDelta);
		// the render thread only marks the end, the Player is stopped here like any other one
		if (this->playing && this->mixFinished)
		{
			this->_stop();
		}
	}

	bool Mixer_Player::_systemIsPlaying() const
	{
		return this->playing;
	}

	unsigned int Mixer_Player::_systemGetBufferPosition() const
	{
		if (this->mixData == nullptr)
		{
			return 0;
		}
		int64_t position = this->mixBytePosition;
		int size = this->buffer->getSize();
		if (this->mixLooping && size > 0)
		{
			position %= size;
		}
		return (unsigned int)position;
	}

	bool Mixer_Player::_systemPreparePlay()
	{
		int bitsPerSample = this->buffer->getBitsPerSample();
		// assuming all bits-per-sample formats are byte-aligned, non-byte-aligned formats are not supported
		if (bitsPerSample != 8 && bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)
		{
			return false;
		}
		return (this->buffer->getChannels() > 0 && this->buffer->getSamplingRate() > 0);
	}

	void Mixer_Player::_systemPrepareBuffer()
	{
		if (this->paused)
		{
			// a paused Player kept its data and its position, it continues where it was paused
			return;
		}
		this->mixChannels = this->buffer->getChannels();
		this->mixBytesPerSample = this->buffer->getBitsPerSample() / 8;
		this->mixFrameSize = this->mixChannels * this->mixBytesPerSample;
		this->mixSamplingRate = this->buffer->getSamplingRate();
		this->mixStreamed = this->sound->isStreamed();
		this->mixLooping = this->looping;
		this->mixFinished = false;
		this->mixBytePosition = this->startOffset;
		if (!this->mixStreamed)
		{
			// the Buffer keeps its data while a Player is bound to it, so the render thread can read it directly
			hstream& stream = this->buffer->getStream();
			this->mixData = (unsigned char*)stream;
			this->mixDataSize = (int)stream.size() / this->mixFrameSize * this->mixFrameSize;
			this->mixPosition = (double)(this->startOffset / this->mixFrameSize);
			return;
		}
		// the start offset of a streamed Sound was already skipped in its Source
		this->mixData = this->streamData;
		this->mixDataSize = STREAM_BUFFER / this->mixFrameSize * this->mixFrameSize;
		this->mixPosition = 0.0;
		this->streamWritten = 0;
		this->streamRead = 0;
		this->streamEnded = false;
		this->_fillStream();
	}

	void Mixer_Player::_systemUpdateGain()
	{
		this->mixGain = this->_calcGain();
	}

	void Mixer_Player::_systemUpdatePitch()
	{
		this->mixPitch = this->pitch;
	}

	void Mixer_Player::_systemPlay()
	{
		// play() on a Player that plays already does not start anything new
		if (this->playing || this->mixData == nullptr)
		{
			return;
		}
		// the first render cycle starts at the current gain instead of ramping up to it
		this->mixAppliedGain = this->mixGain;
		this->playing = true;
		MIXER_MANAGER->_addVoice(this);
	}

	int Mixer_Player::_systemStop()
	{
		if (this->playing)
		{
			MIXER_MANAGER->_removeVoice(this);
			this->playing = false;
		}
		// a stop releases what a pause kept, the next play starts at the beginning
		if (!this->paused && this->mixData != nullptr)
		{
			this->_resetMix();
			this->buffer->rewind();
		}
		return 0;
	}

	int Mixer_Player::_systemUpdateStream()
	{
		this->_fillStream();
		return 0; // because _systemGetBufferPosition() works on this platform properly and doesn't need this
	}

	void Mixer_Player::_fillStream()
	{
		if (this->streamEnded)
		{
			return;
		}
		int64_t written = this->streamWritten;
		int space = this->mixDataSize - (int)(written - this->streamRead);
		// after the first fill the Source is read in whole chunks, not after every render cycle
		if (written > 0 && space < STREAM_BUFFER_SIZE)
		{
			return;
		}
		int size = space / this->mixFrameSize * this->mixFrameSize;
		if (size <= 0)
		{
			return;
		}
		int read = this->buffer->load(this->looping, size);
		if (read > 0)
		{
			const unsigned char* data = (const unsigned char*)this->buffer->getStream();
			int offset = (int)(written % this->mixDataSize);
			int first = hlimitUpper(read, this->mixDataSize - offset);
			memcpy(&this->streamData[offset], data, first);
			if (read > first)
			{
				memcpy(this->streamData, &data[first], read - first);
			}
			// the data has to be complete before the render thread can see that it was written
			this->streamWritten = written + read;
		}
		// a looping Source that delivers nothing would otherwise play silence forever
		if (read < size && (!this->looping || read == 0))
		{
			this->streamEnded = true;
		}
	}

	void Mixer_Player::_resetMix()
	{
		this->mixData = nullptr;
		this->mixDataSize = 0;
		this->mixPosition = 0.0;
		this->mixBytePosition = 0;
		this->mixFinished = false;
		this->streamWritten = 0;
		this->streamRead = 0;
		this->streamEnded = false;
	}

	void Mixer_Player::_mix(float* output, int count, int samplingRate)
	{
		if (this->mixFinished || count <= 0)
		{
			return;
		}
		float gain = this->mixAppliedGain;
		float targetGain = this->mixGain;
		this->mixAppliedGain = targetGain;
		// a fade or a volume change is spread over the whole cycle so it doesn't click
		float gainStep = (targetGain - gain) / count;
		// resampling to the output and the pitch are one step size, so rate and pitch change together like with Varispeed
		double step = (double)this->mixSamplingRate / samplingRate * this->mixPitch;
		if (!this->mixStreamed)
		{
			this->_mixNormal(output, count, step, gain, gainStep);
		}
		else
		{
			this->_mixStream(output, count, step, gain, gainStep);
		}
	}

	void Mixer_Player::_mixNormal(float* output, int count, double step, float gain, float gainStep)
	{
		int frames = this->mixDataSize / this->mixFrameSize;
		if (frames <= 0)
		{
			this->mixFinished = true;
			return;
		}
		double position = this->mixPosition;
		for_iter (i, 0, count)
		{
			int index = (int)position;
			int nextIndex = index + 1;
			if (nextIndex >= frames)
			{
				nextIndex = (this->mixLooping ? 0 : index);
			}
			_mixFrame(&output[i * 2], &this->mixData[index * this->mixFrameSize], &this->mixData[nextIndex * this->mixFrameSize], (float)(position - index),
				this->mixChannels, this->mixBytesPerSample, gain);
			gain += gainStep;
			position += step;
			if (position >= frames)
			{
				if (!this->mixLooping)
				{
					position = frames;
					this->mixFinished = true;
					break;
				}
				position = fmod(position, frames);
			}
		}
		this->mixPosition = position;
		this->mixBytePosition = (int64_t)position * this->mixFrameSize;
	}

	void Mixer_Player::_mixStream(float* output, int count, double step, float gain, float gainStep)
	{
		// read before the written count: when the end was set, everything that was written before it is included in the count
		bool ended = this->streamEnded;
		int64_t read = this->streamRead;
		int available = (int)((this->streamWritten - read) / this->mixFrameSize);
		double fraction = this->mixPosition;
		int consumed = 0;
		for_iter (i, 0, count)
		{
			// an underrun stays silent until the update thread has decoded more
			if (consumed >= available)
			{
				break;
			}
			const unsigned char* frame = &this->mixData[(read + (int64_t)consumed * this->mixFrameSize) % this->mixDataSize];
			const unsigned char* next = frame;
			if (consumed + 1 < available)
			{
				next = &this->mixData[(read + (int64_t)(consumed + 1) * this->mixFrameSize) % this->mixDataSize];
			}
			_mixFrame(&output[i * 2], frame, next, (float)fraction, this->mixChannels, this->mixBytesPerSample, gain);
			gain += gainStep;
			fraction += step;
			int whole = (int)fraction;
			consumed += whole;
			fraction -= whole;
		}
		consumed = hlimitUpper(consumed, available);
		this->streamRead = read + (int64_t)consumed * this->mixFrameSize;
		this->mixPosition = fraction;
		this->mixBytePosition += (int64_t)consumed * this->mixFrameSize;
		if (ended && consumed >= available)
		{
			this->mixFinished = true;
		}
	}

}
#endif
