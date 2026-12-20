/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _OPENAL
#ifndef XAL_OPENAL_AUDIO_MANAGER_H
#define XAL_OPENAL_AUDIO_MANAGER_H

#ifndef __APPLE__
#include <AL/al.h>
#include <AL/alc.h>
#else
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <TargetConditionals.h>
#endif

#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

namespace xal
{
	class Buffer;
	class OpenAL_Player;
	class Player;
	class Sound;

	class OpenAL_AudioManager : public AudioManager
	{
	public:
		friend class OpenAL_Player;

		OpenAL_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");
		~OpenAL_AudioManager();

#ifdef _IOS
		/// @note Registers the AVAudioSession observer: its handler reaches the manager through xal::manager, which xal::init() assigns only after
		/// the constructor has returned.
		void init() override;
#endif

		void suspendOpenALContext();
		bool resumeOpenALContext();
		bool _resumeOpenALContext();

	protected:
		ALCdevice* device = nullptr;
		ALCcontext* context = nullptr;
		int numActiveSources = 0;
#ifdef _IOS // iOS exception handling dealing with Audio Session interruptions
		bool pendingResume = false;
#endif

		Player* _createSystemPlayer(Sound* sound) override;
		unsigned int _allocateSourceId();
		void _releaseSourceId(unsigned int sourceId);
#ifdef _IOS // iOS exception handling dealing with Audio Session interruptions
		void _suspendAudio() override;
		void _resumeAudio() override;
		void _update(float timeDelta) override;
#endif
		void initOpenAL();
		void destroyOpenAL();
		void resetOpenAL();
		
	};
	
}
#endif
#endif
