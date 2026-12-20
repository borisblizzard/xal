/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _FORMAT_OGG
#ifndef XAL_OGG_SOURCE_H
#define XAL_OGG_SOURCE_H

#include <hltypes/hstring.h>
// the applications link Tremor on Android and iOS, libvorbisfile everywhere else
#if defined(__ANDROID__) || defined(_IOS)
#include <tremor/ivorbisfile.h>
#else
#include <vorbis/vorbisfile.h>
#endif

#include "xal/AudioManager.h"

#include "Source.h"

namespace xal
{
	class OGG_Source : public Source
	{
	public:
		OGG_Source(chstr filename, SourceMode sourceMode, BufferMode bufferMode);
		~OGG_Source();

		bool open() override;
		void close() override;
		void rewind() override;
		bool load(hstream& output) override;
		int loadChunk(hstream& output, int size = STREAM_BUFFER_SIZE) override;

	protected:
		OggVorbis_File oggStream;

	};

}

#endif
#endif
