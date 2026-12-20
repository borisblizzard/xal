/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/hlog.h>
#include <hltypes/hresource.h>
#include <hltypes/hstream.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"
#include "xal/xal.h"

#include "Source.h"

namespace xal
{
	Source::Source(chstr filename, const SourceMode& sourceMode, const BufferMode& bufferMode) :
		filename(filename),
		sourceMode(sourceMode),
		bufferMode(bufferMode)
	{
	}

	Source::~Source()
	{
		if (this->stream != nullptr)
		{
			delete this->stream;
		}
	}

	int Source::getRamSize() const
	{
		if (this->sourceMode == SourceMode::Ram && this->stream != nullptr)
		{
			return (int)this->stream->size();
		}
		return 0;
	}

	bool Source::open()
	{
		if (!hresource::exists(this->filename))
		{
			hlog::error(logTag, "Unable to open: " + this->filename);
			this->close();
			return this->streamOpen;
		}
		if (this->stream == nullptr)
		{
			hresource* resource = new hresource;
			resource->open(this->filename);
			if (this->sourceMode == SourceMode::Ram || this->bufferMode == BufferMode::Async)
			{
				this->stream = new hstream();
				this->stream->writeRaw(*resource);
				delete resource;
				this->stream->rewind();
			}
			else // if sourceMode == DISK
			{
				this->stream = resource;
			}
		}
		else
		{
			this->stream->rewind();
		}
		this->streamOpen = true;
		return this->streamOpen;
	}

	void Source::close()
	{
		if (this->streamOpen)
		{
			if (this->sourceMode == SourceMode::Disk)
			{
				delete this->stream;
				this->stream = nullptr;
			}
			this->streamOpen = false;
		}
	}
	
	void Source::rewind()
	{
		if (this->streamOpen)
		{
			this->stream->rewind();
		}
	}
	
	bool Source::load(hstream& output)
	{
		hlog::write(logTag, "Loading file: " + this->filename);
		if (!this->streamOpen)
		{
			hlog::error(logTag, "File not open: " + this->filename);
			return false;
		}
		return true;
	}
	
	int Source::loadChunk(hstream& output, int size)
	{
		if (!this->streamOpen)
		{
			hlog::error(logTag, "File not open: " + this->filename);
			return 0;
		}
		return 1; // means that "something" was read
	}
	
}
