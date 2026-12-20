/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_NOAUDIO_AUDIO_MANAGER_H
#define XAL_NOAUDIO_AUDIO_MANAGER_H

#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

namespace xal
{
	class Buffer;
	class Sound;
	class Player;

	class NoAudio_AudioManager : public AudioManager
	{
	public:
		NoAudio_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");
		~NoAudio_AudioManager();

		hstr findAudioFile(chstr _filename) const override;

	protected:
		Sound* _createSound(chstr filename, chstr categoryName, chstr prefix = "") override;
		Sound* _createSound(chstr name, chstr categoryName, unsigned char* data, int size, int channels, int samplingRate, int bitsPerSample) override;
		Player* _createSystemPlayer(Sound* sound) override;

	};

}
#endif
