/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/harray.h>
#include <hltypes/hrdir.h>
#include <hltypes/hresource.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"
#include "xal/Category.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "Buffer.h"
#include "Source.h"

namespace xal
{
	Sound::Sound(chstr filename, Category* category, chstr prefix) :
		filename(filename),
		category(category)
	{
		this->buffer = xal::manager->_createBuffer(this);
		// extracting filename without extension and prepending the prefix
		this->name = prefix + hresource::withoutExtension(hrdir::baseName(filename));
	}

	Sound::Sound(chstr name, Category* category, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample)
	{
		this->category = category;
		this->buffer = xal::manager->_createBuffer(category, data, size, channels, samplingRate, bitsPerSample);
		// extracting filename without extension and prepending the prefix
		this->name = name;
		// calling this here, because otherwise it would have to be called in the constructor of Buffer
		xal::manager->_convertStream("manual sound in category '" + name + "'", channels, samplingRate, bitsPerSample, this->buffer->getStream());
	}

	Sound::~Sound()
	{
		xal::manager->_destroyBuffer(this->buffer);
	}
	
	int Sound::getSize() const
	{
		return this->buffer->getSize();
	}

	int Sound::getSourceSize() const
	{
		Source* source = this->buffer->getSource();
		if (source == nullptr)
		{
			return 0;
		}
		return source->getRamSize();
	}

	int Sound::getChannels() const
	{
		return this->buffer->getChannels();
	}

	int Sound::getSamplingRate() const
	{
		return this->buffer->getSamplingRate();
	}

	int Sound::getBitsPerSample() const
	{
		return this->buffer->getBitsPerSample();
	}

	float Sound::getDuration() const
	{
		return this->buffer->getDuration();
	}

	Format Sound::getFormat() const
	{
		return this->buffer->getFormat();
	}
	
	float Sound::getBufferIdleTime() const
	{
		return this->buffer->getIdleTime();
	}

	bool Sound::isStreamed() const
	{
		return this->buffer->isStreamed();
	}

	bool Sound::isLoaded() const
	{
		return this->buffer->isLoaded();
	}

	void Sound::readPcmData(hstream& output)
	{
		// the Buffer uses a separate Source for this, a temporary Buffer must not be created, because it would load data depending on the Category
		this->buffer->readPcmData(output);
	}

}
