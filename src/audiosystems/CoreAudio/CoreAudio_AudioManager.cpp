/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _COREAUDIO
#include <AudioToolbox/AudioToolbox.h>
#include <string.h>

#include <hltypes/harray.h>
#include <hltypes/hdir.h>
#include <hltypes/hexception.h>
#include <hltypes/hlog.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hmap.h>
#include <hltypes/hstring.h>
#include <hltypes/hthread.h>

#include "xal/Category.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "audiosystems/CoreAudio/CoreAudio_AudioManager.h"
#include "audiosystems/CoreAudio/CoreAudio_Player.h"
#include "Buffer.h"

#define OUTPUT_CHECK_INTERVAL 1.0f // seconds between checks whether the output unit runs
#define OUTPUT_MAX_FRAMES 4096 // iOS asks for up to 4096 frames per render cycle while the screen is locked

#ifdef _IOS
// implemented in CoreAudio_iOS.mm
void CoreAudio_iOS_init();
void CoreAudio_iOS_registerObservers();
void CoreAudio_iOS_destroy();
bool CoreAudio_iOS_isAudioSessionActive();
bool _restoreCoreAudioSession();
bool hasCoreAudioSessionRestoreFailed();
#endif

namespace xal
{
	CoreAudio_AudioManager::CoreAudio_AudioManager(void* backendId, bool threaded, float updateTime, chstr deviceName) :
		Mixer_AudioManager(backendId, threaded, updateTime, deviceName)
	{
		this->name = AudioSystemType::CoreAudio.getName();
		hlog::write(logTag, "Initializing " + this->name + ".");
#ifdef _IOS
		CoreAudio_iOS_init();
#endif
		// the output unit runs from now on, so starting a Sound only adds it to the mix
		this->enabled = this->_createOutput();
		if (this->enabled)
		{
			this->_startOutput();
		}
	}

	CoreAudio_AudioManager::~CoreAudio_AudioManager()
	{
		hlog::write(logTag, "Destroying " + this->name + ".");
#ifdef _IOS
		CoreAudio_iOS_destroy();
#endif
		this->_destroyOutput();
	}

#ifdef _IOS
	void CoreAudio_AudioManager::init()
	{
		CoreAudio_iOS_registerObservers();
		Mixer_AudioManager::init();
	}
#endif

	Player* CoreAudio_AudioManager::_createSystemPlayer(Sound* sound)
	{
		return new CoreAudio_Player(sound);
	}

	bool CoreAudio_AudioManager::_createOutput()
	{
		AudioComponentDescription description;
		memset(&description, 0, sizeof(AudioComponentDescription));
		description.componentType = kAudioUnitType_Output;
#ifdef _IOS
		description.componentSubType = kAudioUnitSubType_RemoteIO;
#else
		description.componentSubType = kAudioUnitSubType_DefaultOutput;
#endif
		description.componentManufacturer = kAudioUnitManufacturer_Apple;
		AudioComponent component = AudioComponentFindNext(nullptr, &description);
		if (component == nullptr)
		{
			hlog::error(logTag, "Could not find the output unit!");
			return false;
		}
		OSStatus result = AudioComponentInstanceNew(component, &this->outputUnit);
		if (result != noErr)
		{
			hlog::errorf(logTag, "Could not create the output unit: %d", (int)result);
			this->outputUnit = nullptr;
			return false;
		}
		// the mix is float stereo in the manager's sampling rate, the output unit converts it to what the hardware uses
		AudioStreamBasicDescription format;
		memset(&format, 0, sizeof(AudioStreamBasicDescription));
		format.mFormatID = kAudioFormatLinearPCM;
		format.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
		format.mSampleRate = this->samplingRate;
		format.mChannelsPerFrame = 2;
		format.mBitsPerChannel = 32;
		format.mBytesPerFrame = format.mChannelsPerFrame * sizeof(float);
		format.mFramesPerPacket = 1;
		format.mBytesPerPacket = format.mBytesPerFrame;
		result = AudioUnitSetProperty(this->outputUnit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(AudioStreamBasicDescription));
		if (result == noErr)
		{
			UInt32 maxFrames = OUTPUT_MAX_FRAMES;
			AudioUnitSetProperty(this->outputUnit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof(maxFrames));
			AURenderCallbackStruct callback;
			callback.inputProc = &CoreAudio_AudioManager::_render;
			callback.inputProcRefCon = this;
			result = AudioUnitSetProperty(this->outputUnit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &callback, sizeof(AURenderCallbackStruct));
		}
		if (result == noErr)
		{
			result = AudioUnitInitialize(this->outputUnit);
		}
		if (result != noErr)
		{
			hlog::errorf(logTag, "Could not set up the output unit: %d", (int)result);
			AudioComponentInstanceDispose(this->outputUnit);
			this->outputUnit = nullptr;
			return false;
		}
		return true;
	}

	void CoreAudio_AudioManager::_destroyOutput()
	{
		if (this->outputUnit != nullptr)
		{
			this->_stopOutput();
			AudioUnitUninitialize(this->outputUnit);
			AudioComponentInstanceDispose(this->outputUnit);
			this->outputUnit = nullptr;
		}
	}

	bool CoreAudio_AudioManager::_startOutput()
	{
		if (this->outputUnit == nullptr || this->outputRunning)
		{
			return this->outputRunning;
		}
		OSStatus result = AudioOutputUnitStart(this->outputUnit);
		if (result != noErr)
		{
			hlog::warnf(logTag, "Could not start the output unit: %d", (int)result);
			return false;
		}
		this->outputRunning = true;
		return true;
	}

	void CoreAudio_AudioManager::_stopOutput()
	{
		if (this->outputUnit != nullptr && this->outputRunning)
		{
			// waits for a running render cycle, the render callback is not called anymore afterwards
			AudioOutputUnitStop(this->outputUnit);
			this->outputRunning = false;
		}
	}

	bool CoreAudio_AudioManager::_isOutputRunning() const
	{
		UInt32 running = 0;
		UInt32 size = sizeof(running);
		OSStatus result = AudioUnitGetProperty(this->outputUnit, kAudioOutputUnitProperty_IsRunning, kAudioUnitScope_Global, 0, &running, &size);
		return (result == noErr && running != 0);
	}

	void CoreAudio_AudioManager::_updateOutput(float timeDelta)
	{
		if (this->outputUnit == nullptr)
		{
			return;
		}
		if (this->suspended)
		{
			// the Players that fade out for the suspension are mixed until they are paused
			if (this->outputRunning && !this->_hasVoices())
			{
				this->_stopOutput();
			}
			return;
		}
		// the system stops the output unit by itself, e.g. during an interruption that xal was not suspended for
		this->outputCheckTime -= timeDelta;
		if (this->outputCheckTime <= 0.0f)
		{
			this->outputCheckTime = OUTPUT_CHECK_INTERVAL;
			if (this->outputRunning && !this->_isOutputRunning())
			{
				hlog::warn(logTag, "The output unit was stopped by the system, it is started again.");
				this->outputRunning = false;
			}
			this->_startOutput();
		}
	}

	void CoreAudio_AudioManager::_suspendSystem()
	{
		// the Players that fade out for the suspension are mixed until they are paused, _update() stops the output then
		if (!this->_hasVoices())
		{
			this->_stopOutput();
		}
	}

	void CoreAudio_AudioManager::_resumeSystem()
	{
		this->outputCheckTime = OUTPUT_CHECK_INTERVAL;
		// an interruption stops the output unit without telling xal
		if (this->outputRunning && !this->_isOutputRunning())
		{
			this->outputRunning = false;
		}
		this->_startOutput();
	}

	void CoreAudio_AudioManager::_update(float timeDelta)
	{
#ifdef _IOS
		// if the audio session could not be reactivated from a notification callback, keep
		// retrying here on the update thread until it succeeds
		if (hasCoreAudioSessionRestoreFailed())
		{
			if (!_restoreCoreAudioSession())
			{
				hthread::sleep(50.0f);
				return;
			}
		}
		if (this->pendingResume)
		{
			this->_resumeAudio();
		}
#endif
		AudioManager::_update(timeDelta);
		this->_updateOutput(timeDelta);
	}

	OSStatus CoreAudio_AudioManager::_render(void* context, AudioUnitRenderActionFlags* flags, const AudioTimeStamp* timeStamp, UInt32 bus, UInt32 frameCount, AudioBufferList* data)
	{
		CoreAudio_AudioManager* manager = (CoreAudio_AudioManager*)context;
		float* output = (float*)data->mBuffers[0].mData;
		int count = hlimitUpper((int)frameCount, (int)(data->mBuffers[0].mDataByteSize / (2 * sizeof(float))));
		memset(output, 0, data->mBuffers[0].mDataByteSize);
		if (!manager->_mixVoices(output, count, manager->samplingRate))
		{
			*flags |= kAudioUnitRenderAction_OutputIsSilence;
		}
		return noErr;
	}

#ifdef _IOS
	void CoreAudio_AudioManager::suspendCoreAudioSession()
	{
		std::scoped_lock lock(this->mutex);
		hlog::write(logTag, "Suspending Core Audio session.");
		// pause all players immediately without a fade so the output unit is stopped
		// before the AVAudioSession is deactivated
		float suspendResumeFadeTime = this->suspendResumeFadeTime;
		this->suspendResumeFadeTime = 0.0f;
		AudioManager::_suspendAudio();
		this->suspendResumeFadeTime = suspendResumeFadeTime;
	}

	void CoreAudio_AudioManager::resumeCoreAudioSession()
	{
		std::scoped_lock lock(this->mutex);
		this->_resumeCoreAudioSession();
	}

	void CoreAudio_AudioManager::_resumeCoreAudioSession()
	{
		hlog::write(logTag, "Resuming Core Audio session.");
		// the actual restart of the output unit and the players happens on the update thread,
		// so just flag it here
		this->pendingResume = true;
	}

	void CoreAudio_AudioManager::resetCoreAudioSession()
	{
		std::scoped_lock lock(this->mutex);
		hlog::write(logTag, "Resetting Core Audio session after media services reset.");
		// Every Core Audio object is invalid after a media services reset. The players are
		// reset to a stopped state and a new output unit is made, which the next update starts.
		// Playback is not automatically resumed in this case.
		for (Player* player : this->players)
		{
			((CoreAudio_Player*)player)->_resetSystem();
		}
		this->suspendedPlayers.clear();
		this->pendingResume = false;
		this->suspended = false;
		this->_destroyOutput();
		this->enabled = this->_createOutput();
		this->outputCheckTime = 0.0f;
	}

	void CoreAudio_AudioManager::_suspendAudio()
	{
		AudioManager::_suspendAudio();
		this->pendingResume = false;
	}

	void CoreAudio_AudioManager::_resumeAudio()
	{
		AudioManager::_resumeAudio();
		this->pendingResume = false;
	}
#endif

}
#endif
