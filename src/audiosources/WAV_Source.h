/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _FORMAT_WAV
#ifndef XAL_WAV_SOURCE_H
#define XAL_WAV_SOURCE_H

#include <hltypes/hresource.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

#include "Source.h"

namespace xal
{
	class WAV_Source : public Source
	{
	public:
		WAV_Source(chstr filename, SourceMode sourceMode, BufferMode bufferMode);
		~WAV_Source();

		bool open() override;
		void rewind() override;
		bool load(hstream& output) override;
		int loadChunk(hstream& output, int size = STREAM_BUFFER_SIZE) override;

	protected:
		int64_t dataPosition = 0;

		bool _readHeader();
		void _findData();

	};

}

#endif
#endif
