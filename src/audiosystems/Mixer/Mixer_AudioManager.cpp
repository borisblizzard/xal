/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#if defined(_COREAUDIO) || defined(_AAUDIO)
#include <algorithm>

#include <hltypes/harray.h>
#include <hltypes/hltypesUtil.h>
#include <hltypes/hstring.h>

#include "audiosystems/Mixer/Mixer_AudioManager.h"
#include "audiosystems/Mixer/Mixer_Player.h"

#define RENDER_LOCK_ATTEMPTS 100 // a few microseconds

namespace xal
{
	Mixer_AudioManager::Mixer_AudioManager(void* backendId, bool threaded, float updateTime, chstr deviceName) :
		AudioManager(backendId, threaded, updateTime, deviceName)
	{
	}

	Player* Mixer_AudioManager::_createSystemPlayer(Sound* sound)
	{
		return new Mixer_Player(sound);
	}

	void Mixer_AudioManager::_addVoice(Mixer_Player* player)
	{
		std::scoped_lock lock(this->voicesMutex);
		this->voices |= player;
	}

	void Mixer_AudioManager::_removeVoice(Mixer_Player* player)
	{
		std::scoped_lock lock(this->voicesMutex);
		this->voices /= player;
	}

	bool Mixer_AudioManager::_hasVoices()
	{
		std::scoped_lock lock(this->voicesMutex);
		return (this->voices.size() > 0);
	}

	bool Mixer_AudioManager::_mixVoices(float* output, int count, int samplingRate)
	{
		// the render thread must never wait for another thread, but adding or removing a voice takes only microseconds,
		// so the lock is tried a few times before this cycle stays silent
		std::unique_lock lock(this->voicesMutex, std::defer_lock);
		for_iter (i, 0, RENDER_LOCK_ATTEMPTS)
		{
			if (lock.try_lock())
			{
				break;
			}
		}
		if (!lock.owns_lock() || this->voices.size() == 0)
		{
			return false;
		}
		for (Mixer_Player* player : this->voices)
		{
			player->_mix(output, count, samplingRate);
		}
		lock.unlock();
		for_iter (i, 0, count * 2)
		{
			output[i] = std::clamp(output[i], -1.0f, 1.0f);
		}
		return true;
	}

}
#endif
