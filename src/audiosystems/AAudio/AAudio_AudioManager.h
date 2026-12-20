/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _AAUDIO
#ifndef XAL_AAUDIO_AUDIO_MANAGER_H
#define XAL_AAUDIO_AUDIO_MANAGER_H

#include <aaudio/AAudio.h>
#include <atomic>
#include <mutex>

#include <hltypes/hstring.h>

#include "audiosystems/Mixer/Mixer_AudioManager.h"

namespace xal
{
	/// @note All playing Players are mixed in software into one output stream. An OpenSL ES audio player per Sound blocked the calling thread
	/// for about 19 ms at every start, and the system allows only a few dozen of them.
	/// @note The stream runs only while Players play and for a moment afterwards. It is started and stopped by _updateSystem(), outside of the lock.
	class AAudio_AudioManager : public Mixer_AudioManager
	{
	public:
		AAudio_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");
		~AAudio_AudioManager();

	protected:
		/// @brief The output stream that plays the mix.
		AAudioStream* stream = nullptr;
		/// @brief Sampling rate of the stream, the voices are mixed in it.
		int streamSamplingRate = 0;
		/// @brief Whether the stream was opened with low latency.
		bool streamLowLatency = false;
		/// @brief Whether the stream was started.
		bool streamRunning = false;
		/// @brief Time until the stream is checked again: a stream that is not connected anymore is replaced, a closed one is opened again.
		float streamCheckTime = 0.0f;
		/// @brief Time since the last voice was removed.
		float streamIdleTime = 0.0f;
		/// @brief The last error that the error callback reported, AAUDIO_OK if none.
		std::atomic<aaudio_result_t> streamError{AAUDIO_OK};
		/// @brief Guards the stream, which is updated without the lock of the AudioManager.
		std::mutex streamMutex;

		/// @note This method is not thread-safe and is for internal usage only.
		bool _openStream();
		/// @note This method is not thread-safe and is for internal usage only.
		void _closeStream();
		/// @note This method is not thread-safe and is for internal usage only.
		bool _startStream();
		/// @note This method is not thread-safe and is for internal usage only.
		void _stopStream();

		void _suspendSystem() override;
		void _updateSystem(float timeDelta) override;

		/// @brief The data callback of the stream, mixes all voices.
		static aaudio_data_callback_result_t _render(AAudioStream* stream, void* userData, void* audioData, int32_t frameCount);
		/// @brief The error callback of the stream.
		static void _error(AAudioStream* stream, void* userData, aaudio_result_t error);

	};

}
#endif
#endif
