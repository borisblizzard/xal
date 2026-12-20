/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _DIRECTSOUND
#ifndef XAL_DIRECTSOUND_AUDIO_MANAGER_H
#define XAL_DIRECTSOUND_AUDIO_MANAGER_H

#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

struct IDirectSound;
struct _DSCAPS;

namespace xal
{
	class Buffer;
	class Player;
	class Sound;
	class Source;

	class DirectSound_AudioManager : public AudioManager
	{
	public:
		IDirectSound* dsDevice = nullptr;
		_DSCAPS* dsCaps = nullptr;

		DirectSound_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");
		~DirectSound_AudioManager();

	protected:
		Player* _createSystemPlayer(Sound* sound) override;

	};

}
#endif
#endif
