/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _FORMAT_FLAC
#ifndef XAL_FLAC_SOURCE_H
#define XAL_FLAC_SOURCE_H

#include <hltypes/hstring.h>

#include "Source.h"

namespace xal
{
	class FLAC_Source : public Source
	{
	public:
		FLAC_Source(chstr filename, SourceMode sourceMode, BufferMode bufferMode);
		~FLAC_Source();

		bool open() override;
		void close() override;
		void rewind() override;
		bool load(hstream& output) override;
		int loadChunk(hstream& output, int size = STREAM_BUFFER_SIZE) override;

	};

}

#endif
#endif
