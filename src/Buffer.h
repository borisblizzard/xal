/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_BUFFER_H
#define XAL_BUFFER_H

#include <condition_variable>
#include <mutex>

#include <hltypes/hltypesUtil.h>
#include <hltypes/hstream.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

#include "Utility.h"

namespace xal
{
	class BufferAsync;
	class Player;
	class Sound;
	class Source;

	class Buffer
	{
	public:
		friend class AudioManager;
		friend class BufferAsync;

		Buffer(Sound* sound);
		Buffer(Category* category, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample);
		~Buffer();

		HL_DEFINE_GET(hstr, filename, Filename);
		HL_DEFINE_GET(int, fileSize, FileSize);
		inline hstream& getStream() { return this->stream; } // volatile
		HL_DEFINE_GET(Source*, source, Source);
		HL_DEFINE_GET(float, idleTime, IdleTime);

		int getSize(); // volatile
		int getChannels(); // volatile
		int getSamplingRate(); // volatile
		int getBitsPerSample(); // volatile
		float getDuration(); // volatile
		Format getFormat() const;
		bool isLoaded(); // volatile
		bool isAsyncLoadQueued(); // volatile
		bool isStreamed() const;
		bool isMemoryManaged() const;
		// TODO
		//bool setOffset(int value);

		void prepare();
		bool prepareAsync();
		void reload(Sound* sound);
		int load(bool looping, int size = STREAM_BUFFER_SIZE);
		int skip(int size);
		void bind(Player* player, bool playerPaused);
		void unbind(Player* player, bool playerPaused);
		void keepLoaded();
		void rewind();

		int calcOutputSize(int size);
		int calcInputSize(int size);
		void readPcmData(hstream& output);

	protected:
		hstr filename;
		int fileSize = 0;
		BufferMode mode = BufferMode::Full;
		bool loaded = false;
		hstream stream;
		bool asyncLoadQueued = false;
		bool asyncLoadDiscarded = false;
		std::mutex asyncLoadMutex;
		/// @brief _waitForAsyncLoad() waits with this until the data has been loaded or discarded.
		std::condition_variable asyncLoadVariable;
		Source* source = nullptr;
		bool loadedMetaData = false;
		int size = 0;
		int channels = 2;
		int samplingRate = 44100;
		int bitsPerSample = 16;
		float duration = 0.0f;
		harray<Player*> boundPlayers;
		float idleTime = 0.0f;
		
		void _createSource(Category* category);
		void _destroySource();

		void _update(float timeDelta);
		void _tryLoadMetaData();
		bool _tryClearMemory();

		bool _prepareAsyncStream();
		void _decodeFromAsyncStream();
		void _waitForAsyncLoad(float timeout = 0.0f);

	};

}

#endif
