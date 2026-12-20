/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifdef _COREAUDIO
#ifndef XAL_COREAUDIO_AUDIO_MANAGER_H
#define XAL_COREAUDIO_AUDIO_MANAGER_H

#include <AudioToolbox/AudioToolbox.h>

#include <hltypes/hstring.h>

#include "audiosystems/Mixer/Mixer_AudioManager.h"

namespace xal
{
	class Buffer;
	class CoreAudio_Player;
	class Player;
	class Sound;

	/// @note All playing Players are mixed in software into one output unit that keeps running. A system voice per Sound (an AudioQueue) blocked the
	/// calling thread for 10 to 25 ms at every start, and AudioToolbox runs such calls one at a time for the whole process.
	class CoreAudio_AudioManager : public Mixer_AudioManager
	{
	public:
		friend class CoreAudio_Player;

		CoreAudio_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");
		~CoreAudio_AudioManager();

#ifdef _IOS
		/// @note Registers the AVAudioSession observers: their handlers reach the manager through xal::manager, which xal::init() assigns only after
		/// the constructor has returned.
		void init() override;

		// iOS specific handling of AVAudioSession interruptions. These are driven by the
		// notifications set up in CoreAudio_iOS.mm.
		/// @brief Pauses all playback and lets the AVAudioSession be deactivated. (mutexed)
		void suspendCoreAudioSession();
		/// @brief Flags playback to be restarted on the next update. (mutexed)
		void resumeCoreAudioSession();
		/// @brief Flags playback to be restarted on the next update. (not thread-safe, mutex must be held)
		void _resumeCoreAudioSession();
		/// @brief Stops all playback and makes a new output unit after a media services reset. (mutexed)
		void resetCoreAudioSession();
#endif

	protected:
		/// @brief The output unit that plays the mix.
		AudioUnit outputUnit = nullptr;
		/// @brief Whether the output unit was started.
		bool outputRunning = false;
		/// @brief Time until the output unit is checked again, it is started again if the system has stopped it or a start failed.
		float outputCheckTime = 0.0f;

		Player* _createSystemPlayer(Sound* sound) override;

		/// @note This method is not thread-safe and is for internal usage only.
		bool _createOutput();
		/// @note This method is not thread-safe and is for internal usage only.
		void _destroyOutput();
		/// @note This method is not thread-safe and is for internal usage only.
		bool _startOutput();
		/// @note This method is not thread-safe and is for internal usage only.
		void _stopOutput();
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isOutputRunning() const;
		/// @note This method is not thread-safe and is for internal usage only.
		void _updateOutput(float timeDelta);

		void _suspendSystem() override;
		void _resumeSystem() override;
		void _update(float timeDelta) override;

#ifdef _IOS
		/// @brief Whether a resume is pending and should be performed on the update thread.
		bool pendingResume = false;

		void _suspendAudio() override;
		void _resumeAudio() override;
#endif

		/// @brief The render callback of the output unit, mixes all voices.
		static OSStatus _render(void* context, AudioUnitRenderActionFlags* flags, const AudioTimeStamp* timeStamp, UInt32 bus, UInt32 frameCount, AudioBufferList* data);

	};

}
#endif
#endif
