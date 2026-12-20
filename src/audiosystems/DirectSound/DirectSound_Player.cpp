/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _DIRECTSOUND
#define __HL_INCLUDE_PLATFORM_HEADERS
#include <hltypes/hplatform.h>
#include <dsound.h>

#include <hltypes/hlog.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hstring.h>

#include "xal/Sound.h"
#include "xal/xal.h"

#include "audiosystems/DirectSound/DirectSound_AudioManager.h"
#include "audiosystems/DirectSound/DirectSound_Player.h"
#include "Buffer.h"
#include "Utility.h"

namespace xal
{
	DirectSound_Player::DirectSound_Player(Sound* sound) :
		Player(sound)
	{
	}

	DirectSound_Player::~DirectSound_Player()
	{
		// AudioManager calls _stop before destruction
		this->_systemReleaseData();
	}

	void DirectSound_Player::_update(float timeDelta)
	{
		Player::_update(timeDelta);
		// DirectSound stops a buffer by itself when a Sound that isn't looped or streamed reaches its end, the Player has to be stopped as well
		if (this->playing && !this->_systemIsPlaying())
		{
			this->_stop();
		}
	}

	bool DirectSound_Player::_systemIsPlaying() const
	{
		if (this->dsBuffer == nullptr)
		{
			return false;
		}
		unsigned long status;
		this->dsBuffer->GetStatus(&status);
		return ((status & DSBSTATUS_PLAYING) != 0);
	}

	unsigned int DirectSound_Player::_systemGetBufferPosition() const
	{
		unsigned long position = 0;
		if (this->dsBuffer != nullptr)
		{
			this->dsBuffer->GetCurrentPosition(&position, nullptr);
		}
		return (unsigned int)position;
	}

	float DirectSound_Player::_systemGetOffset() const
	{
		return (float)this->_systemGetBufferPosition();
	}

	void DirectSound_Player::_systemSetOffset(float value)
	{
		if (this->dsBuffer != nullptr)
		{
			this->dsBuffer->SetCurrentPosition((DWORD)value);
		}
	}

	bool DirectSound_Player::_systemPreparePlay()
	{
		if (this->dsBuffer != nullptr)
		{
			return true;
		}
		WAVEFORMATEX wavefmt;
		wavefmt.cbSize = 0;
		wavefmt.nChannels = this->buffer->getChannels();
		wavefmt.nSamplesPerSec = this->buffer->getSamplingRate();
		wavefmt.wBitsPerSample = this->buffer->getBitsPerSample();
		wavefmt.wFormatTag = WAVE_FORMAT_PCM;
		wavefmt.nBlockAlign = wavefmt.nChannels * wavefmt.wBitsPerSample / 8; // standard calculation of WAV PCM data
		wavefmt.nAvgBytesPerSec = wavefmt.nSamplesPerSec * wavefmt.nBlockAlign; // standard calculation of WAV PCM data
		DSBUFFERDESC bufferDesc;
		memset(&bufferDesc, 0, sizeof(DSBUFFERDESC));
		bufferDesc.dwSize = sizeof(DSBUFFERDESC);
		bufferDesc.dwFlags = (DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLPOSITIONNOTIFY | DSBCAPS_GLOBALFOCUS);
		bufferDesc.dwBufferBytes = (!this->sound->isStreamed() ? this->buffer->getSize() : STREAM_BUFFER);
		bufferDesc.lpwfxFormat = &wavefmt;
		HRESULT result = ((DirectSound_AudioManager*)xal::manager)->dsDevice->CreateSoundBuffer(&bufferDesc, &this->dsBuffer, nullptr);
		if (FAILED(result))
		{
			this->dsBuffer = nullptr;
			return false;
		}
		return true;
	}

	void DirectSound_Player::_systemPrepareBuffer()
	{
		if (!this->sound->isStreamed())
		{
			hstream& stream = this->buffer->getStream();
			this->_copyBuffer(stream, (int)stream.size());
			if (!this->paused && this->startOffset > 0)
			{
				this->dsBuffer->SetCurrentPosition((DWORD)this->startOffset);
			}
			return;
		}
		int count = STREAM_BUFFER_COUNT;
		if (!this->paused)
		{
			this->bufferIndex = 0;
		}
		else
		{
			count -= this->bufferQueued;
		}
		if (count > 0)
		{
			count = this->_fillBuffers(this->bufferIndex, count);
			this->bufferCount += count;
			if (count > 0)
			{
				this->_copyBuffer(this->buffer->getStream(), STREAM_BUFFER_SIZE, count);
			}
			if (this->bufferQueued < STREAM_BUFFER_COUNT)
			{
				count = STREAM_BUFFER_COUNT - this->bufferQueued;
				this->_copySilence(STREAM_BUFFER_SIZE, count);
			}
		}
	}

	void DirectSound_Player::_systemReleaseData()
	{
		// the DirectSound buffer has the size and the format of the data that it was created for
		if (this->dsBuffer != nullptr)
		{
			this->dsBuffer->Release();
			this->dsBuffer = nullptr;
		}
	}

	void DirectSound_Player::_copyBuffer(hstream& stream, int size, int count)
	{
		void* write1 = nullptr;
		void* write2 = nullptr;
		unsigned long length1 = 0;
		unsigned long length2 = 0;
		int lockOffset = 0;
		if (this->sound->isStreamed())
		{
			lockOffset = this->bufferIndex * STREAM_BUFFER_SIZE;
		}
		HRESULT result = this->dsBuffer->Lock(lockOffset, size * count, &write1, &length1, &write2, &length2, 0);
		if (FAILED(result))
		{
			hlog::error(logTag, "Cannot lock buffer for: " + this->sound->getFilename());
			return;
		}
		if (write1 != nullptr)
		{
			memcpy(write1, &stream[0], length1);
		}
		if (write2 != nullptr)
		{
			memcpy(write2, &stream[(int64_t)length1], length2);
		}
		this->dsBuffer->Unlock(write1, length1, write2, length2);
		if (this->sound->isStreamed())
		{
			this->bufferIndex = (this->bufferIndex + count) % STREAM_BUFFER_COUNT;
			this->bufferQueued += count;
		}
	}

	void DirectSound_Player::_copySilence(int size, int count)
	{
		void* write1 = nullptr;
		void* write2 = nullptr;
		unsigned long length1;
		unsigned long length2;
		int lockOffset = 0;
		if (this->sound->isStreamed())
		{
			lockOffset = this->bufferIndex * STREAM_BUFFER_SIZE;
		}
		HRESULT result = this->dsBuffer->Lock(lockOffset, size * count, &write1, &length1, &write2, &length2, 0);
		if (FAILED(result))
		{
			hlog::error(logTag, "Cannot lock buffer for: " + this->sound->getFilename());
			return;
		}
		if (write1 != nullptr)
		{
			memset(write1, 0, length1);
		}
		if (write2 != nullptr)
		{
			memset(write2, 0, length2);
		}
		this->dsBuffer->Unlock(write1, length1, write2, length2);
		if (this->sound->isStreamed())
		{
			this->bufferIndex = (this->bufferIndex + count) % STREAM_BUFFER_COUNT;
			this->bufferQueued += count;
		}
	}

	void DirectSound_Player::_systemUpdateGain()
	{
		if (this->dsBuffer != nullptr)
		{
			float gain = this->_calcGain();
			LONG value = DSBVOLUME_MIN;
			if (gain > 0.0f)
			{
				value = (LONG)(log10(gain) / 4 * (DSBVOLUME_MAX - DSBVOLUME_MIN));
			}
			this->dsBuffer->SetVolume(value);
		}
	}

	void DirectSound_Player::_systemUpdatePitch()
	{
		if (this->dsBuffer != nullptr)
		{
			DWORD freq = (DWORD)(this->pitch * this->buffer->getSamplingRate());
			DWORD limit = ((DirectSound_AudioManager*)xal::manager)->dsCaps->dwMaxSecondarySampleRate;
			this->dsBuffer->SetFrequency(hlimitUpper(freq, limit));
		}
	}

	void DirectSound_Player::_systemPlay()
	{
		if (this->dsBuffer != nullptr)
		{
			this->dsBuffer->Play(0, 0, (this->looping || this->sound->isStreamed() ? DSBPLAY_LOOPING : 0));
			this->playing = true;
		}
	}

	int DirectSound_Player::_systemStop()
	{
		int result = 0;
		this->playing = false;
		if (this->dsBuffer != nullptr)
		{
			this->dsBuffer->Stop();
			if (this->sound->isStreamed())
			{
				if (this->paused)
				{
					int processed = this->_getProcessedBuffersCount();
					this->bufferIndex = (this->bufferIndex + processed) % STREAM_BUFFER_COUNT;
					this->bufferCount -= processed;
					this->bufferQueued -= processed;
					result = processed * STREAM_BUFFER_SIZE;
				}
				else
				{
					this->bufferIndex = 0;
					this->bufferCount = 0;
					this->bufferQueued = 0;
					this->buffer->rewind();
				}
			}
			if (!this->paused)
			{
				this->_systemSetOffset(0); // reset buffer position 0 on stop
			}
		}
		return result;
	}

	int DirectSound_Player::_systemUpdateStream()
	{
		if (this->bufferCount == 0)
		{
			this->_stop();
			return 0;
		}
		int processed = this->_getProcessedBuffersCount();
		if (processed == 0)
		{
			return 0;
		}
		this->bufferCount = hlimitLower(this->bufferCount - processed, 0);
		this->bufferQueued = hlimitLower(this->bufferQueued - processed, 0);
		int count = this->_fillBuffers(this->bufferIndex, processed);
		if (count > 0)
		{
			this->_copyBuffer(this->buffer->getStream(), STREAM_BUFFER_SIZE, count);
			this->bufferCount += count;
		}
		if (!this->looping && this->bufferQueued < STREAM_BUFFER_COUNT)
		{
			count = STREAM_BUFFER_COUNT - this->bufferQueued;
			this->_copySilence(STREAM_BUFFER_SIZE, count);
		}
		if (this->bufferCount == 0)
		{
			this->_stop();
			processed = 0;
		}
		return (processed * STREAM_BUFFER_SIZE);
	}

	int DirectSound_Player::_getProcessedBuffersCount() const
	{
		return ((this->_systemGetBufferPosition() / STREAM_BUFFER_SIZE +
			STREAM_BUFFER_COUNT - this->bufferIndex) % STREAM_BUFFER_COUNT);
	}

	int DirectSound_Player::_fillBuffers(int index, int count)
	{
		int size = this->buffer->load(this->looping, count * STREAM_BUFFER_SIZE);
		return (size + STREAM_BUFFER_SIZE - 1) / STREAM_BUFFER_SIZE;
	}

}
#endif
