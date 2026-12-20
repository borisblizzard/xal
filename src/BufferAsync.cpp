/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#define __HL_INCLUDE_PLATFORM_HEADERS
#include <hltypes/hplatform.h>
#if defined(__ANDROID__) || defined(__APPLE__)
#include <unistd.h>
#endif

#include <hltypes/harray.h>
#include <hltypes/hmap.h>
#include <hltypes/hstream.h>
#include <hltypes/hstring.h>

#include "xal/xal.h"

#include "Buffer.h"
#include "BufferAsync.h"

namespace xal
{
	harray<Buffer*> BufferAsync::buffers;
	harray<Buffer*> BufferAsync::activeBuffers; // the buffers that the threads are working with right now
	int BufferAsync::loaded = 0;
	std::mutex BufferAsync::queueMutex;
	std::condition_variable BufferAsync::queueVariable;
	std::condition_variable BufferAsync::activeVariable;
	std::condition_variable BufferAsync::runningVariable;

	hthread BufferAsync::readerThread(&BufferAsync::_read, "XAL async loader");
	bool BufferAsync::readerRunning = false;

	harray<hthread*> BufferAsync::decoderThreads;
	harray<hthread*> BufferAsync::finishedDecoderThreads;

	static int cpus = 0; // needed, because certain calls are made when fetching SystemInfo that are not allowed to be made in secondary threads on some platforms

	bool BufferAsync::queueLoad(Buffer* buffer)
	{
		if (cpus == 0)
		{
#ifdef _WIN32
			SYSTEM_INFO w32info;
			GetNativeSystemInfo(&w32info);
			cpus = w32info.dwNumberOfProcessors;
#elif defined(__APPLE__) // not sure why, but for Apple hardware the ONLN one is used (possibly some hardware may have locked available cores)
			cpus = (int)sysconf(_SC_NPROCESSORS_ONLN);
#else // on Android and other Unix it's better to use CONF since they are more flexible than Apple's hardware and might switch cores on/off dynamically
			cpus = (int)sysconf(_SC_NPROCESSORS_CONF);
#endif
		}
		std::scoped_lock lock(BufferAsync::queueMutex);
		if (BufferAsync::buffers.has(buffer))
		{
			return false;
		}
		BufferAsync::buffers += buffer;
		if (!BufferAsync::readerRunning)
		{
			BufferAsync::readerRunning = true;
			// a reader thread that has just cleared the flag is not waited for anywhere else
			BufferAsync::readerThread.join();
			BufferAsync::readerThread.start();
		}
		else
		{
			// the reader thread might be waiting for the decoder threads
			BufferAsync::queueVariable.notify_one();
		}
		return true;
	}

	bool BufferAsync::prioritizeLoad(Buffer* buffer)
	{
		std::scoped_lock lock(BufferAsync::queueMutex);
		if (!BufferAsync::buffers.has(buffer))
		{
			return false;
		}
		int index = BufferAsync::buffers.indexOf(buffer);
		if (index >= BufferAsync::loaded) // if not loaded from disk yet
		{
			if (index > BufferAsync::loaded) // if not already at the front
			{
				BufferAsync::buffers.removeAt(index);
				BufferAsync::buffers.insertAt(BufferAsync::loaded, buffer);
			}
		}
		else if (index > 0) // if data was already loaded in RAM, but not decoded and not already at the front
		{
			BufferAsync::buffers.removeAt(index);
			BufferAsync::buffers.addFirst(buffer);
		}
		return true;
	}

	void BufferAsync::cancelLoad(Buffer* buffer)
	{
		std::unique_lock lock(BufferAsync::queueMutex);
		int index = BufferAsync::buffers.indexOf(buffer);
		if (index >= 0)
		{
			BufferAsync::buffers.removeAt(index);
			if (index < BufferAsync::loaded) // if data was already loaded in RAM, but not decoded
			{
				BufferAsync::loaded--;
			}
		}
		// a thread that is working with the buffer right now can't be interrupted so it has to finish first
		BufferAsync::activeVariable.wait(lock, [buffer] { return !BufferAsync::activeBuffers.has(buffer); });
	}

	bool BufferAsync::isRunning()
	{
		std::scoped_lock lock(BufferAsync::queueMutex);
		return BufferAsync::readerRunning;
	}

	void BufferAsync::waitForThreads()
	{
		std::unique_lock lock(BufferAsync::queueMutex);
		// the reader thread only ends after all decoder threads have ended
		BufferAsync::runningVariable.wait(lock, [] { return !BufferAsync::readerRunning; });
		BufferAsync::readerThread.join();
	}

	void BufferAsync::_read(hthread* thread)
	{
		bool running = true;
		std::unique_lock lock(BufferAsync::queueMutex, std::defer_lock);
		while (running)
		{
			running = false;
			// check for new queued textures
			lock.lock();
			if (BufferAsync::buffers.size() > BufferAsync::loaded)
			{
				running = true;
				Buffer* buffer = BufferAsync::buffers[BufferAsync::loaded];
				BufferAsync::activeBuffers += buffer; // the buffer must not be destroyed while it's used without the lock
				lock.unlock();
				bool streamLoaded = buffer->_prepareAsyncStream();
				lock.lock();
				BufferAsync::activeBuffers -= buffer;
				BufferAsync::activeVariable.notify_all();
				int index = BufferAsync::buffers.indexOf(buffer); // it's possible that the queue was rearranged in the meantime
				if (index >= 0) // otherwise the load was canceled in the meantime and the buffer isn't queued anymore
				{
					if (streamLoaded)
					{
						if (index >= BufferAsync::loaded)
						{
							if (index > BufferAsync::loaded) // if texture was moved towards the back of the queue
							{
								// put it back to the current decoder position
								BufferAsync::buffers.removeAt(index);
								BufferAsync::buffers.insertAt(BufferAsync::loaded, buffer);
							}
						}
						BufferAsync::loaded++;
					}
					else // it was canceled
					{
						BufferAsync::buffers.removeAt(index);
					}
				}
			}
			else if (BufferAsync::loaded > 0 || BufferAsync::decoderThreads.size() > 0)
			{
				// nothing to read, but the decoder threads are still running, a newly queued buffer or a decoder thread that has finished
				// wakes this up
				BufferAsync::queueVariable.wait(lock, []
				{
					return (BufferAsync::buffers.size() > BufferAsync::loaded || BufferAsync::finishedDecoderThreads.size() > 0);
				});
			}
			int size = BufferAsync::loaded;
			harray<hthread*> finishedThreads = BufferAsync::finishedDecoderThreads;
			BufferAsync::finishedDecoderThreads.clear();
			lock.unlock();
			// the threads that have finished are joined first so that they don't prevent creating new ones
			if (BufferAsync::decoderThreads.size() > 0)
			{
				running = true;
				for (hthread* decoderThread : finishedThreads)
				{
					BufferAsync::decoderThreads /= decoderThread;
					decoderThread->join();
					delete decoderThread;
				}
			}
			// create new worker threads if needed
			if (size > 0)
			{
				running = true;
				size = hlimitUpper(size, cpus) - BufferAsync::decoderThreads.size();
				for_iter (i, 0, size)
				{
					hthread* decoderThread = new hthread(&BufferAsync::_decode, "XAL async decoder");
					BufferAsync::decoderThreads += decoderThread;
					decoderThread->start();
				}
			}
			if (!running)
			{
				// decided within the lock, so that a buffer that is queued from here on starts the thread again
				lock.lock();
				if (BufferAsync::buffers.size() > 0)
				{
					running = true;
				}
				else
				{
					BufferAsync::readerRunning = false;
					BufferAsync::runningVariable.notify_all();
				}
				lock.unlock();
			}
		}
	}

	void BufferAsync::_decode(hthread* thread)
	{
		std::unique_lock lock(BufferAsync::queueMutex);
		while (BufferAsync::loaded > 0)
		{
			Buffer* buffer = BufferAsync::buffers.removeFirst();
			BufferAsync::loaded--;
			BufferAsync::activeBuffers += buffer; // the buffer must not be destroyed while it's used without the lock
			lock.unlock();
			buffer->_decodeFromAsyncStream();
			lock.lock();
			BufferAsync::activeBuffers -= buffer;
			BufferAsync::activeVariable.notify_all();
		}
		BufferAsync::finishedDecoderThreads += thread;
		BufferAsync::queueVariable.notify_one();
	}

}
