/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _FORMAT_WAV
#include <limits.h>
#include <string.h>

#include <hltypes/hlog.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hresource.h>
#include <hltypes/hstream.h>

#include "xal/AudioManager.h"
#include "xal/xal.h"

#include "audiosources/WAV_Source.h"

#define FORMAT_PCM 0x0001
#define FORMAT_EXTENSIBLE 0xFFFE
#define FORMAT_CHUNK_SIZE 16 // the part of the format chunk that every WAV file has
#define FORMAT_CHUNK_EXTENSIBLE_SIZE 40

namespace xal
{
	WAV_Source::WAV_Source(chstr filename, SourceMode sourceMode, BufferMode bufferMode) :
		Source(filename, sourceMode, bufferMode)
	{
	}

	WAV_Source::~WAV_Source()
	{
		this->close();
	}

	bool WAV_Source::open()
	{
		Source::open();
		if (!this->streamOpen)
		{
			return false;
		}
		if (!this->_readHeader())
		{
			hlog::error(logTag, "WAV: unsupported format or invalid data: " + this->filename);
			this->close();
			return false;
		}
		this->_findData();
		return this->streamOpen;
	}

	void WAV_Source::rewind()
	{
		if (this->streamOpen)
		{
			this->_findData();
		}
	}

	bool WAV_Source::_readHeader()
	{
		// data will be reloaded, clearing it here
		this->size = 0;
		this->duration = 0.0f;
		this->dataPosition = 0;
		unsigned char buffer[FORMAT_CHUNK_SIZE] = {0};
		if (this->stream->readRaw(buffer, 12) != 12 || memcmp(buffer, "RIFF", 4) != 0 || memcmp(&buffer[8], "WAVE", 4) != 0)
		{
			return false;
		}
		unsigned short formatTag = 0;
		unsigned short channels = 0;
		unsigned int samplingRate = 0;
		unsigned short bitsPerSample = 0;
		int64_t dataSize = 0;
		bool formatFound = false;
		bool dataFound = false;
		unsigned int chunkSize = 0;
		int64_t chunkPosition = 0;
		while (!formatFound || !dataFound)
		{
			if (this->stream->readRaw(buffer, 8) != 8) // tag and size of the next chunk
			{
				return false;
			}
			memcpy(&chunkSize, &buffer[4], 4);
			chunkPosition = this->stream->position();
			if (!formatFound && memcmp(buffer, "fmt ", 4) == 0)
			{
				if (chunkSize < FORMAT_CHUNK_SIZE || this->stream->readRaw(buffer, FORMAT_CHUNK_SIZE) != FORMAT_CHUNK_SIZE)
				{
					return false;
				}
				memcpy(&formatTag, &buffer[0], 2);
				memcpy(&channels, &buffer[2], 2);
				memcpy(&samplingRate, &buffer[4], 4);
				// byte rate and block align aren't needed
				memcpy(&bitsPerSample, &buffer[14], 2);
				if (formatTag == FORMAT_EXTENSIBLE && chunkSize >= FORMAT_CHUNK_EXTENSIBLE_SIZE)
				{
					// the actual format is the first value of the sub-format that comes after the extension size, the valid bits per sample and the channel mask
					this->stream->seek(8);
					if (this->stream->readRaw(buffer, 2) != 2)
					{
						return false;
					}
					memcpy(&formatTag, buffer, 2);
				}
				if (formatTag != FORMAT_PCM) // only uncompressed PCM data is supported
				{
					return false;
				}
				if (channels == 0 || samplingRate == 0 || samplingRate > (unsigned int)INT_MAX || bitsPerSample < 8)
				{
					return false;
				}
				formatFound = true;
			}
			else if (!dataFound && memcmp(buffer, "data", 4) == 0)
			{
				this->dataPosition = chunkPosition;
				dataSize = hlimitUpper((int64_t)chunkSize, this->stream->size() - chunkPosition); // an invalid size must not go beyond the end of the file
				dataFound = true;
			}
			this->stream->seek(chunkPosition + chunkSize, hseek::Start);
			if ((chunkSize & 1) != 0)
			{
				// chunks are word-aligned so a chunk with an odd size is followed by a padding byte (0), but some files don't have it
				if (this->stream->readRaw(buffer, 1) == 1 && buffer[0] != 0)
				{
					this->stream->seek(-1);
				}
			}
		}
		this->channels = channels;
		this->samplingRate = samplingRate;
		this->bitsPerSample = bitsPerSample;
		int frameSize = this->channels * this->bitsPerSample / 8;
		dataSize = hlimitLower(hlimitUpper(dataSize, (int64_t)INT_MAX), (int64_t)0);
		this->size = (int)(dataSize - dataSize % frameSize); // only complete frames can be played
		this->duration = (float)this->size / ((float)this->samplingRate * frameSize);
		return true;
	}

	void WAV_Source::_findData()
	{
		this->stream->seek(this->dataPosition, hseek::Start);
	}

	bool WAV_Source::load(hstream& output)
	{
		if (!Source::load(output))
		{
			return false;
		}
		if (this->size <= 0)
		{
			return false;
		}
		this->_findData();
		int remaining = (int)output.prepareManualWriteRaw(this->size);
		if (remaining <= 0)
		{
			return false;
		}
		unsigned char* buffer = (unsigned char*)&output[(int)output.position()];
		int read = (int)this->stream->readRaw(buffer, remaining);
		if (read < remaining)
		{
			memset(&buffer[read], 0, remaining - read);
		}
		return true;
	}

	int WAV_Source::loadChunk(hstream& output, int size)
	{
		if (Source::loadChunk(output, size) == 0)
		{
			return 0;
		}
		// the data chunk doesn't have to be the last chunk in the file so only what is left of it may be read
		size = hlimitUpper(size, (int)(this->dataPosition + this->size - this->stream->position()));
		size = (int)output.prepareManualWriteRaw(size);
		if (size <= 0)
		{
			return 0;
		}
		int result = (int)this->stream->readRaw((unsigned char*)&output[(int)output.position()], size);
		if (result < size)
		{
			output.truncate(output.position() + (int64_t)result); // if there wasn't enough data to fill the entire ouput buffer
		}
		return result;
	}

}
#endif
