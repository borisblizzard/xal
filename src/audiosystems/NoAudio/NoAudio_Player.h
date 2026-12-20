/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_NOAUDIO_PLAYER_H
#define XAL_NOAUDIO_PLAYER_H

#include "xal/Player.h"

namespace xal
{
	class Buffer;
	class Sound;

	class NoAudio_Player : public Player
	{
	public:
		NoAudio_Player(Sound* sound);

	protected:
		bool playing = false;

		bool _systemIsPlaying() const override;
		void _systemPlay() override;
		int _systemStop() override;

	};

}
#endif
