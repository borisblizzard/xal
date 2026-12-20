/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/hltypesUtil.h>
#include <hltypes/hstring.h>

#include "audiosystems/NoAudio/NoAudio_Player.h"

namespace xal
{
	NoAudio_Player::NoAudio_Player(Sound* sound) :
		Player(sound)
	{
	}

	bool NoAudio_Player::_systemIsPlaying() const
	{
		return this->playing;
	}

	void NoAudio_Player::_systemPlay()
	{
		this->playing = true;
	}

	int NoAudio_Player::_systemStop()
	{
		this->playing = false;
		return 0;
	}

}
