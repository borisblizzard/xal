/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _COREAUDIO
#include "xal/AudioManager.h"
#include "xal/xal.h"

#include "audiosystems/CoreAudio/CoreAudio_AudioManager.h"
#include "audiosystems/CoreAudio/CoreAudio_Player.h"

#define COREAUDIO_MANAGER ((CoreAudio_AudioManager*)xal::manager)

namespace xal
{
	CoreAudio_Player::CoreAudio_Player(Sound* sound) :
		Mixer_Player(sound)
	{
	}

#ifdef _IOS
	void CoreAudio_Player::_resetSystem()
	{
		// After a media services reset the manager makes a new output unit. The Player is
		// taken out of the mix and reset to a stopped state.
		if (this->playing)
		{
			COREAUDIO_MANAGER->_removeVoice(this);
			this->playing = false;
		}
		this->_resetMix();
	}
#endif

}
#endif
