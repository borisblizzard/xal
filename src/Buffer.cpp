/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <string.h> // required on Unix because of memset usage

#include <hltypes/harray.h>
#include <hltypes/hlog.h>
#include <hltypes/hresource.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"
#include "xal/Category.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "Buffer.h"
#include "BufferAsync.h"
#include "Source.h"

namespace xal
{
	Buffer::Buffer(Sound* sound) :
		filename(sound->getFilename())
	{
		this->_createSource(sound->getCategory());
	}

	Buffer::Buffer(Category* category, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample) :
		fileSize(size),
		loaded(true),
		loadedMetaData(true),
		size(size),
		channels(channels),
		samplingRate(samplingRate),
		bitsPerSample(bitsPerSample)
	{
		// there is no Source that could provide the data later so it has to be copied
		if (data != nullptr && size > 0)
		{
			this->stream.clear(size);
			this->stream.writeRaw(data, size);
			this->stream.rewind();
		}
		this->size = (int)this->stream.size();
		this->duration = (float)this->size / (this->samplingRate * this->channels * this->bitsPerSample / 8);
	}

	Buffer::~Buffer()
	{
		this->_destroySource();
	}
	
	int Buffer::getSize()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		this->_tryLoadMetaData();
		return this->size;
	}

	int Buffer::getChannels()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		this->_tryLoadMetaData();
		return this->channels;
	}

	int Buffer::getSamplingRate()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		this->_tryLoadMetaData();
		return this->samplingRate;
	}

	int Buffer::getBitsPerSample()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		this->_tryLoadMetaData();
		return this->bitsPerSample;
	}

	float Buffer::getDuration()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		this->_tryLoadMetaData();
		return this->duration;
	}

	Format Buffer::getFormat() const
	{
		if (this->filename == "" && this->source == nullptr)
		{
			return Format::Memory;
		}
		return AudioManager::_findFormat(this->filename);
	}

	bool Buffer::isLoaded()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		return this->loaded;
	}

	bool Buffer::isAsyncLoadQueued()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		return this->asyncLoadQueued;
	}

	bool Buffer::isStreamed() const
	{
		return (this->mode == BufferMode::Streamed);
	}

	bool Buffer::isMemoryManaged() const
	{
		return (this->mode == BufferMode::Managed);
	}

	void Buffer::prepare()
	{
		{
			std::unique_lock lock(this->asyncLoadMutex);
			this->asyncLoadDiscarded = false; // a possible previous unload call must be canceled
			if (!xal::manager->isEnabled() || this->loaded || this->source == nullptr)
			{
				this->asyncLoadQueued = false;
				this->loaded = true;
				this->asyncLoadVariable.notify_all();
				return;
			}
			if (this->asyncLoadQueued)
			{
				if (!this->loaded)
				{
					lock.unlock();
					this->_waitForAsyncLoad();
				}
				return;
			}
			if (!this->isStreamed())
			{
				this->loaded = true;
				this->asyncLoadVariable.notify_all();
				this->source->open();
				this->stream.clear(this->source->getSize());
				this->source->load(this->stream);
				this->source->close();
				xal::manager->_convertStream(this->source, this->stream);
				return;
			}
		}
		// streamed sounds cannot be loaded asynchronously and hence require no mutex locking
		if (!this->source->isOpen())
		{
			this->source->open();
			this->_tryLoadMetaData();
		}
	}

	bool Buffer::prepareAsync()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		if (!xal::manager->isEnabled() || this->loaded)
		{
			this->loaded = true;
			this->asyncLoadVariable.notify_all();
			return false;
		}
		if (this->isStreamed())
		{
			hlog::warn(logTag, "Streamed sound cannot be loaded asynchronously: " + this->getFilename());
			return false;
		}
		this->asyncLoadDiscarded = false;
		if (!this->asyncLoadQueued) // this check is down here to allow the upper error messages to be displayed
		{
			this->asyncLoadQueued = BufferAsync::queueLoad(this);
		}
		return this->asyncLoadQueued;
	}

	void Buffer::reload(Sound* sound)
	{
		this->_destroySource();
		this->filename = sound->getFilename();
		this->stream.clear(1);
		this->loadedMetaData = false;
		this->_createSource(sound->getCategory());
	}

	int Buffer::load(bool looping, int size)
	{
		this->keepLoaded();
		if (!xal::manager->isEnabled())
		{
			return 0;
		}
		std::scoped_lock lock(this->asyncLoadMutex);
		if (this->isStreamed() && this->source != nullptr && this->source->isOpen())
		{
			this->stream.clear(STREAM_BUFFER);
			int read = this->source->loadChunk(this->stream, size);
			size -= read;
			if (size > 0)
			{
				this->stream.seek(read);
				if (!looping)
				{
					// if stream isn't empty, fill the rest with silence so systems that depend on same-sized chunks don't get messed up
					if (this->stream.size() > 0)
					{
						this->stream.fill(0, size);
						this->stream.truncate(read);
					}
				}
				else
				{
					while (size > 0)
					{
						this->source->rewind();
						int read = this->source->loadChunk(this->stream, size);
						if (read == 0) // to prevent an infinite loop
						{
							break;
						}
						size -= read;
						this->stream.seek(read);
					}
				}
				this->stream.rewind();
			}
			xal::manager->_convertStream(this->source, this->stream);
		}
		return (int)this->stream.size();
	}

	int Buffer::skip(int size)
	{
		this->keepLoaded();
		if (!xal::manager->isEnabled())
		{
			return 0;
		}
		std::scoped_lock lock(this->asyncLoadMutex);
		int result = 0;
		if (this->isStreamed() && this->source != nullptr && this->source->isOpen())
		{
			// sources can't seek so the data is decoded and discarded, the stream is cleared by the next load anyway
			while (result < size)
			{
				this->stream.clear(STREAM_BUFFER_SIZE);
				int read = this->source->loadChunk(this->stream, hlimitUpper(size - result, STREAM_BUFFER_SIZE));
				if (read == 0)
				{
					break;
				}
				result += read;
			}
		}
		return result;
	}

	void Buffer::bind(Player* player, bool playerPaused)
	{
		this->boundPlayers |= player;
	}

	void Buffer::unbind(Player* player, bool playerPaused)
	{
		if (!playerPaused)
		{
			this->boundPlayers /= player;
		}
		std::scoped_lock lock(this->asyncLoadMutex);
		if ((this->boundPlayers.size() == 0 && this->mode == BufferMode::OnDemand) || this->mode == BufferMode::Streamed)
		{
			this->stream.clear(1);
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = true;
			this->loaded = false;
		}
		if (this->boundPlayers.size() == 0 && this->mode == BufferMode::Streamed)
		{
			if (this->source != nullptr)
			{
				this->source->close();
			}
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = true;
			this->loaded = false;
		}
		this->asyncLoadVariable.notify_all();
	}

	void Buffer::keepLoaded()
	{
		this->idleTime = 0.0f;
	}

	void Buffer::rewind()
	{
		if (this->source != nullptr)
		{
			this->source->rewind();
		}
		else
		{
			this->stream.rewind();
		}
	}

	int Buffer::calcOutputSize(int size)
	{
		return hround((float)size * xal::manager->getSamplingRate() * xal::manager->getChannels() * xal::manager->getBitsPerSample() /
			((float)this->getSamplingRate() * this->getChannels() * this->getBitsPerSample()));
	}

	int Buffer::calcInputSize(int size)
	{
		return hround((float)size * this->getSamplingRate() * this->getChannels() * this->getBitsPerSample() /
			((float)xal::manager->getSamplingRate() * xal::manager->getChannels() * xal::manager->getBitsPerSample()));
	}

	void Buffer::readPcmData(hstream& output)
	{
		if (this->source == nullptr)
		{
			// raw PCM data has no Source and it's never unloaded or changed so the stream can be used directly
			if (this->stream.size() > 0)
			{
				int64_t written = output.writeRaw((unsigned char*)this->stream, (int)this->stream.size());
				if (written > 0)
				{
					output.seek(-written);
				}
			}
			return;
		}
		// no mutex locking, because a separate source is used
		if (this->getFormat() != Format::Unknown)
		{
			Source* source = xal::manager->_createSource(this->filename, SourceMode::Disk, BufferMode::Full, this->getFormat());
			source->open();
			if (source->getSize() > 0)
			{
				source->load(output);
				xal::manager->_convertStream(source, output);
			}
			source->close();
			delete source;
		}
	}

	void Buffer::_createSource(Category* category)
	{
		this->fileSize = (int)hresource::hinfo(this->filename).size;
		this->mode = category->getBufferMode();
		this->source = xal::manager->_createSource(this->filename, category->getSourceMode(), this->mode, this->getFormat());
		if (xal::manager->isEnabled() && this->getFormat() != Format::Unknown)
		{
			if (this->mode == BufferMode::Full)
			{
				this->prepare();
			}
			else if (this->mode == BufferMode::Async)
			{
				this->prepareAsync();
			}
		}
	}

	void Buffer::_destroySource()
	{
		{
			std::scoped_lock lock(this->asyncLoadMutex);
			this->asyncLoadQueued = false; // an async loading thread that has already taken this Buffer from the queue will skip it
			this->asyncLoadDiscarded = false;
			this->loaded = false;
		}
		// the async loading threads must not access this Buffer anymore, the mutex must not be locked here since they might still need it
		BufferAsync::cancelLoad(this);
		if (this->source != nullptr)
		{
			delete this->source;
			this->source = nullptr;
		}
	}

	void Buffer::_update(float timeDelta)
	{
		this->idleTime += timeDelta;
		if (this->idleTime >= xal::manager->getIdlePlayerUnloadTime())
		{
			this->_tryClearMemory();
		}
	}

	void Buffer::_tryLoadMetaData()
	{
		if (!this->loadedMetaData && this->source != nullptr)
		{
			bool open = this->source->isOpen();
			if (!open)
			{
				this->source->open();
			}
			this->size = this->source->getSize();
			this->channels = this->source->getChannels();
			this->samplingRate = this->source->getSamplingRate();
			this->bitsPerSample = this->source->getBitsPerSample();
			this->duration = this->source->getDuration();
			this->loadedMetaData = true;
			if (!open)
			{
				this->source->close();
			}
		}
	}

	bool Buffer::_tryClearMemory()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		if (this->isMemoryManaged() && this->boundPlayers.size() == 0 && this->source != nullptr && (this->loaded || this->mode == BufferMode::Streamed))
		{
			hlog::debug(logTag, "Clearing memory for: " + this->filename);
			this->stream.clear((int64_t)256);
			this->source->close();
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = true;
			this->loaded = false;
			this->asyncLoadVariable.notify_all();
			return true;
		}
		return false;
	}

	bool Buffer::_prepareAsyncStream()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		if (!this->asyncLoadQueued || this->asyncLoadDiscarded || this->source == nullptr)
		{
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = false;
			return false;
		}
		this->source->open();
		if (!this->source->isOpen())
		{
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = false;
			return false;
		}
		return true;
	}

	void Buffer::_decodeFromAsyncStream()
	{
		std::scoped_lock lock(this->asyncLoadMutex);
		if (!this->asyncLoadQueued || this->asyncLoadDiscarded || this->loaded || this->source == nullptr)
		{
			if (this->source != nullptr)
			{
				this->source->close();
			}
			this->asyncLoadQueued = false;
			this->asyncLoadDiscarded = false;
			return;
		}
		this->_tryLoadMetaData();
		this->stream.clear(this->source->getSize());
		this->source->load(this->stream);
		xal::manager->_convertStream(this->source, this->stream);
		this->source->close();
		this->asyncLoadQueued = false;
		this->asyncLoadDiscarded = false;
		this->loaded = true;
		this->asyncLoadVariable.notify_all();
	}

	void Buffer::_waitForAsyncLoad(float timeout)
	{
		BufferAsync::prioritizeLoad(this);
		std::unique_lock lock(this->asyncLoadMutex);
		auto ended = [this] { return (this->loaded || this->asyncLoadDiscarded); };
		if (timeout > 0.0f)
		{
			if (!this->asyncLoadVariable.wait_for(lock, std::chrono::duration<float>(timeout), ended))
			{
				return;
			}
		}
		else
		{
			this->asyncLoadVariable.wait(lock, ended);
		}
		if (this->asyncLoadDiscarded)
		{
			this->loaded = false;
		}
		this->asyncLoadQueued = false;
		this->asyncLoadDiscarded = false;
	}

}
