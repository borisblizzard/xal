/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#if defined(_COREAUDIO) || defined(_AAUDIO)
#ifndef XAL_MIXER_AUDIO_MANAGER_H
#define XAL_MIXER_AUDIO_MANAGER_H

#include <mutex>

#include <hltypes/harray.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"

namespace xal
{
	class Mixer_Player;
	class Player;
	class Sound;

	/// @note The backend that derives from this class owns the output and calls _mixVoices() from its render thread.
	class Mixer_AudioManager : public AudioManager
	{
	public:
		friend class Mixer_Player;

		Mixer_AudioManager(void* backendId, bool threaded = false, float updateTime = 0.01f, chstr deviceName = "");

	protected:
		/// @brief The Players that are mixed into the output.
		harray<Mixer_Player*> voices;
		/// @brief Guards voices and the mixing state of the Players against the render thread.
		/// @note The render thread only tries to lock it and never waits for another thread.
		std::mutex voicesMutex;

		Player* _createSystemPlayer(Sound* sound) override;

		void _addVoice(Mixer_Player* player);
		void _removeVoice(Mixer_Player* player);
		bool _hasVoices(); // volatile

		/// @brief Adds all voices to the output.
		/// @param[in,out] output Interleaved stereo frames.
		/// @param[in] count Number of frames.
		/// @param[in] samplingRate Sampling rate of the output.
		/// @return False if nothing was mixed, because there are no voices or they could not be locked in time.
		/// @note Called by the render thread, it never waits for another thread.
		bool _mixVoices(float* output, int count, int samplingRate);

	};

}
#endif
#endif
