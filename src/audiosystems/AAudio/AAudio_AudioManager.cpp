/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _AAUDIO
#include <algorithm>
#include <string.h>

#include <hltypes/hlog.h>
#include <hltypes/hstring.h>
#include <hltypes/hthread.h>

#include "xal/xal.h"

#include "audiosystems/AAudio/AAudio_AudioManager.h"

#define STREAM_CHECK_INTERVAL 1.0f // seconds between checks whether the stream runs and is connected
#define STREAM_IDLE_TIME 1.0f // seconds without voices until the stream is stopped
#define STREAM_STOP_TIMEOUT 100000000LL // nanoseconds
#define CLOSE_DELAY_MIN 10 // milliseconds
#define CLOSE_DELAY_MAX 100 // milliseconds

namespace xal
{
	AAudio_AudioManager::AAudio_AudioManager(void* backendId, bool threaded, float updateTime, chstr deviceName) :
		Mixer_AudioManager(backendId, threaded, updateTime, deviceName)
	{
		this->name = AudioSystemType::AAudio.getName();
		hlog::write(logTag, "Initializing " + this->name + ".");
		this->enabled = this->_openStream();
	}

	AAudio_AudioManager::~AAudio_AudioManager()
	{
		hlog::write(logTag, "Destroying " + this->name + ".");
		this->_closeStream();
	}

	bool AAudio_AudioManager::_openStream()
	{
		bool lowLatency = xal::isLowLatency();
		AAudioStreamBuilder* builder = nullptr;
		aaudio_result_t result = AAudio_createStreamBuilder(&builder);
		if (result != AAUDIO_OK)
		{
			hlog::errorf(logTag, "Could not create the output stream builder: %s", AAudio_convertResultToText(result));
			return false;
		}
		// without a sampling rate the stream gets the one of the device, and the mixer resamples every Sound to it
		AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
		AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
		AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
		AAudioStreamBuilder_setChannelCount(builder, 2);
		AAudioStreamBuilder_setPerformanceMode(builder, (lowLatency ? AAUDIO_PERFORMANCE_MODE_LOW_LATENCY : AAUDIO_PERFORMANCE_MODE_NONE));
		AAudioStreamBuilder_setDataCallback(builder, &AAudio_AudioManager::_render, this);
		AAudioStreamBuilder_setErrorCallback(builder, &AAudio_AudioManager::_error, this);
		this->stream = nullptr;
		result = AAudioStreamBuilder_openStream(builder, &this->stream);
		if (result != AAUDIO_OK && lowLatency)
		{
			hlog::warnf(logTag, "Could not open the output stream with low latency, it is opened without: %s", AAudio_convertResultToText(result));
			AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
			this->stream = nullptr;
			result = AAudioStreamBuilder_openStream(builder, &this->stream);
		}
		AAudioStreamBuilder_delete(builder);
		if (result != AAUDIO_OK)
		{
			hlog::errorf(logTag, "Could not open the output stream: %s", AAudio_convertResultToText(result));
			this->stream = nullptr;
			return false;
		}
		if (AAudioStream_getFormat(this->stream) != AAUDIO_FORMAT_PCM_FLOAT || AAudioStream_getChannelCount(this->stream) != 2)
		{
			hlog::errorf(logTag, "The output stream does not have the requested format: format %d, %d channels",
				(int)AAudioStream_getFormat(this->stream), AAudioStream_getChannelCount(this->stream));
			AAudioStream_close(this->stream);
			this->stream = nullptr;
			return false;
		}
		this->streamSamplingRate = AAudioStream_getSampleRate(this->stream);
		this->streamLowLatency = lowLatency;
		this->streamRunning = false;
		this->streamError = AAUDIO_OK;
		hlog::writef(logTag, "Opened the output stream: %d Hz, %d frames per burst, %d frames buffered, %s latency.", this->streamSamplingRate,
			AAudioStream_getFramesPerBurst(this->stream), AAudioStream_getBufferSizeInFrames(this->stream),
			(AAudioStream_getPerformanceMode(this->stream) == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY ? "low" : "normal"));
		return true;
	}

	void AAudio_AudioManager::_closeStream()
	{
		if (this->stream == nullptr)
		{
			return;
		}
		this->_stopStream();
		aaudio_stream_state_t state = AAUDIO_STREAM_STATE_UNKNOWN;
		AAudioStream_waitForStateChange(this->stream, AAUDIO_STREAM_STATE_STOPPING, &state, STREAM_STOP_TIMEOUT);
		// the data callback can still run after the stream was stopped, closing the stream before it is done crashes on some versions of Android;
		// the delay is the one of Google's Oboe library
		int burstTime = 1 + AAudioStream_getFramesPerBurst(this->stream) * 1000 / this->streamSamplingRate;
		hthread::sleep((double)std::clamp(burstTime, CLOSE_DELAY_MIN, CLOSE_DELAY_MAX));
		AAudioStream_close(this->stream);
		this->stream = nullptr;
	}

	bool AAudio_AudioManager::_startStream()
	{
		if (this->stream == nullptr || this->streamRunning)
		{
			return this->streamRunning;
		}
		aaudio_result_t result = AAudioStream_requestStart(this->stream);
		if (result != AAUDIO_OK)
		{
			hlog::warnf(logTag, "Could not start the output stream: %s", AAudio_convertResultToText(result));
			return false;
		}
		this->streamRunning = true;
		return true;
	}

	void AAudio_AudioManager::_stopStream()
	{
		if (this->stream != nullptr && this->streamRunning)
		{
			AAudioStream_requestStop(this->stream);
			this->streamRunning = false;
		}
	}

	void AAudio_AudioManager::_suspendSystem()
	{
		// the Players that fade out for the suspension are mixed until they are paused, _updateSystem() stops the stream after them
		if (!this->_hasVoices())
		{
			std::scoped_lock lock(this->streamMutex);
			this->_stopStream();
		}
	}

	void AAudio_AudioManager::_updateSystem(float timeDelta)
	{
		if (!this->enabled)
		{
			return;
		}
		std::scoped_lock lock(this->streamMutex);
		aaudio_result_t error = this->streamError.exchange(AAUDIO_OK);
		if (error != AAUDIO_OK && this->stream != nullptr)
		{
			// Android 11 can report a disconnect as a timeout, so every error replaces the stream
			hlog::warnf(logTag, "The output stream reported an error, it is replaced: %s", AAudio_convertResultToText(error));
			this->_closeStream();
			this->streamCheckTime = 0.0f;
		}
		if (this->stream != nullptr && this->streamLowLatency != xal::isLowLatency())
		{
			hlog::write(logTag, "The latency was changed, the output stream is replaced.");
			this->_closeStream();
			this->streamCheckTime = 0.0f;
		}
		this->streamCheckTime -= timeDelta;
		if (this->streamCheckTime <= 0.0f)
		{
			this->streamCheckTime = STREAM_CHECK_INTERVAL;
			if (this->stream != nullptr)
			{
				aaudio_stream_state_t state = AAudioStream_getState(this->stream);
				if (state == AAUDIO_STREAM_STATE_DISCONNECTED)
				{
					hlog::warn(logTag, "The output stream was disconnected, it is replaced.");
					this->_closeStream();
				}
				else if (this->streamRunning && state != AAUDIO_STREAM_STATE_STARTING && state != AAUDIO_STREAM_STATE_STARTED)
				{
					hlog::warnf(logTag, "The output stream was stopped by the system: %s", AAudio_convertStreamStateToText(state));
					this->streamRunning = false;
				}
			}
			if (this->stream == nullptr && !this->_openStream())
			{
				return;
			}
		}
		if (this->stream == nullptr)
		{
			return;
		}
		if (this->_hasVoices())
		{
			this->streamIdleTime = 0.0f;
			if (!this->_startStream())
			{
				// the system disconnects the stream of an application that was frozen in the background, the next check opens a new one
				this->_closeStream();
			}
			return;
		}
		this->streamIdleTime += timeDelta;
		// a running stream keeps the system's mixer and the output hardware working, even if it plays only silence
		if (this->streamIdleTime >= STREAM_IDLE_TIME)
		{
			this->_stopStream();
		}
	}

	aaudio_data_callback_result_t AAudio_AudioManager::_render(AAudioStream* stream, void* userData, void* audioData, int32_t frameCount)
	{
		AAudio_AudioManager* manager = (AAudio_AudioManager*)userData;
		float* output = (float*)audioData;
		memset(output, 0, frameCount * 2 * sizeof(float));
		manager->_mixVoices(output, frameCount, manager->streamSamplingRate);
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}

	void AAudio_AudioManager::_error(AAudioStream* stream, void* userData, aaudio_result_t error)
	{
		// the stream must not be stopped or closed on this thread, _updateSystem() replaces it
		((AAudio_AudioManager*)userData)->streamError = error;
	}

}
#endif
