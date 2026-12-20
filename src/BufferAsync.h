/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_BUFFER_ASYNC_H
#define XAL_BUFFER_ASYNC_H

#include <condition_variable>
#include <mutex>

#include <hltypes/harray.h>
#include <hltypes/hlist.h>
#include <hltypes/hmap.h>
#include <hltypes/hstream.h>
#include <hltypes/hstring.h>
#include <hltypes/hthread.h>

namespace xal
{
	class Buffer;

	class BufferAsync
	{
	public:
		static bool queueLoad(Buffer* buffer);
		static bool prioritizeLoad(Buffer* buffer);
		static void cancelLoad(Buffer* buffer);
		static bool isRunning();
		/// @brief Waits until the reader thread and the decoder threads have ended and joins the reader thread.
		/// @note They end by themselves once nothing is queued anymore.
		static void waitForThreads();

	protected:
		static harray<Buffer*> buffers;
		static harray<Buffer*> activeBuffers;
		static int loaded;
		static std::mutex queueMutex;
		// the reader thread waits with this until there is something to read or a decoder thread that has finished
		static std::condition_variable queueVariable;
		// cancelLoad() waits with this until no thread is working with the buffer anymore
		static std::condition_variable activeVariable;
		// waitForThreads() waits with this until the reader thread has ended
		static std::condition_variable runningVariable;

		static hthread readerThread;
		static bool readerRunning;

		static harray<hthread*> decoderThreads;
		// the decoder threads that have left their loop, hthread::isRunning() turns false only after the thread function has returned
		static harray<hthread*> finishedDecoderThreads;

		inline BufferAsync() { }
		inline ~BufferAsync() { }

		static void _read(hthread* thread);
		static void _decode(hthread* thread);

	};
	
}

#endif
