/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _DIRECTSOUND
#include <dsound.h>

#include <hltypes/hlog.h>
#include <hltypes/hstring.h>

#include "xal/xal.h"

#include "audiosystems/DirectSound/DirectSound_AudioManager.h"
#include "audiosystems/DirectSound/DirectSound_Player.h"

namespace xal
{
	DirectSound_AudioManager::DirectSound_AudioManager(void* backendId, bool threaded, float updateTime, chstr deviceName) :
		AudioManager(backendId, threaded, updateTime, deviceName)
	{
		this->name = AudioSystemType::DirectSound.getName();
		hlog::write(logTag, "Initializing " + this->name + ".");
		HRESULT result = DirectSoundCreate(nullptr, &this->dsDevice, nullptr);
		if (FAILED(result))
		{
			this->dsDevice = nullptr;
			hlog::error(logTag, "Could not create device!");
			return;
		}
		result = this->dsDevice->SetCooperativeLevel((HWND)backendId, DSSCL_NORMAL);
		if (FAILED(result))
		{
			this->dsDevice->Release();
			this->dsDevice = nullptr;
			hlog::error(logTag, "Could not set cooperative level!");
			return;
		}
		this->dsCaps = new _DSCAPS();
		memset(this->dsCaps, 0, sizeof(_DSCAPS));
		this->dsCaps->dwSize = sizeof(_DSCAPS);
		result = this->dsDevice->GetCaps(this->dsCaps);
		if (result != DS_OK)
		{
			this->dsCaps->dwMaxSecondarySampleRate = 100000; // just in case. 100k is guaranteed to be always supported on all DS hardware
			hlog::error(logTag, "Failed fetching DirectSound device caps");
		}
		else
		{
			hlog::writef(logTag, "DirectSound device caps: { maxSampleRate = %u }", this->dsCaps->dwMaxSecondarySampleRate);
		}
		this->enabled = true;
	}

	DirectSound_AudioManager::~DirectSound_AudioManager()
	{
		hlog::write(logTag, "Destroying " + this->name + ".");
		if (this->dsDevice != nullptr)
		{
			this->dsDevice->Release();
			this->dsDevice = nullptr;
			delete this->dsCaps;
			this->dsCaps = nullptr;
		}
	}
	
	Player* DirectSound_AudioManager::_createSystemPlayer(Sound* sound)
	{
		return new DirectSound_Player(sound);
	}

}
#endif
