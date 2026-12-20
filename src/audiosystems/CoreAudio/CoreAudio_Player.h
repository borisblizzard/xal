/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _COREAUDIO
#ifndef XAL_COREAUDIO_PLAYER_H
#define XAL_COREAUDIO_PLAYER_H

#include "audiosystems/Mixer/Mixer_Player.h"

namespace xal
{
	class Sound;
	class CoreAudio_AudioManager;

	class CoreAudio_Player : public Mixer_Player
	{
	public:
		friend class CoreAudio_AudioManager;

		CoreAudio_Player(Sound* sound);

	protected:
#ifdef _IOS
		/// @brief Takes the Player out of the mix and resets its state after a media services reset.
		void _resetSystem();
#endif

	};

}
#endif
#endif
