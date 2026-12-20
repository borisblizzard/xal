/// @file
///
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#if defined(_COREAUDIO) || defined(_AAUDIO)
#ifndef XAL_MIXER_PLAYER_H
#define XAL_MIXER_PLAYER_H

#include <atomic>
#include <stdint.h>

#include "xal/Player.h"

#include "Utility.h"

namespace xal
{
	class Buffer;
	class Sound;
	class Mixer_AudioManager;

	/// @note A Player has no system voice of its own, Mixer_AudioManager mixes all playing Players into one output.
	/// The render thread uses the members that start with "mix" and "stream" only while it holds the manager's voicesMutex, and the Player changes
	/// the non-atomic ones only while it is not one of the manager's voices.
	class Mixer_Player : public Player
	{
	public:
		friend class Mixer_AudioManager;

		Mixer_Player(Sound* sound);
		~Mixer_Player();

	protected:
		bool playing = false;
		/// @brief The PCM data that is mixed: the Buffer's data of a non-streamed Sound, streamData of a streamed one.
		unsigned char* mixData = nullptr;
		/// @brief Size of mixData in bytes, whole frames only.
		int mixDataSize = 0;
		int mixChannels = 2;
		int mixBytesPerSample = 2;
		int mixFrameSize = 4;
		int mixSamplingRate = 44100;
		bool mixStreamed = false;
		bool mixLooping = false;
		/// @brief Position in frames in the data of a non-streamed Sound; of a streamed Sound only the fraction between the frame at streamRead and the next one.
		double mixPosition = 0.0;
		/// @brief The gain at the end of the last render cycle, a new gain is reached gradually over the next cycle.
		float mixAppliedGain = 0.0f;
		std::atomic<float> mixGain{0.0f};
		std::atomic<float> mixPitch{1.0f};
		/// @brief Position in the Sound in bytes, start offset included.
		std::atomic<int64_t> mixBytePosition{0};
		/// @brief Set by the render thread when a Sound that does not loop was played to its end.
		std::atomic<bool> mixFinished{false};
		/// @brief Ring buffer of decoded data of a streamed Sound, the update thread writes it and the render thread reads it.
		unsigned char* streamData = nullptr;
		/// @brief Bytes written into streamData since the start of the playback.
		std::atomic<int64_t> streamWritten{0};
		/// @brief Bytes of streamData that were mixed since the start of the playback.
		std::atomic<int64_t> streamRead{0};
		/// @brief Set when the Source has no more data for a streamed Sound.
		std::atomic<bool> streamEnded{false};

		void _update(float timeDelta) override;

		bool _systemIsPlaying() const override;
		unsigned int _systemGetBufferPosition() const override;
		bool _systemNeedsStreamedBufferPositionCorrection() const override { return false; }
		bool _systemPreparePlay() override;
		void _systemPrepareBuffer() override;
		void _systemUpdateGain() override;
		void _systemUpdatePitch() override;
		void _systemPlay() override;
		int _systemStop() override;
		int _systemUpdateStream() override;

		/// @brief Decodes the next data of a streamed Sound into the free part of streamData.
		void _fillStream();
		/// @brief Forgets the data and the position, so the next play starts at the beginning.
		void _resetMix();
		/// @brief Mixes the next frames of this Player into the output.
		/// @param[in,out] output Interleaved stereo frames.
		/// @param[in] count Number of frames.
		/// @param[in] samplingRate Sampling rate of the output.
		/// @note Called by the render thread while it holds the manager's voicesMutex.
		void _mix(float* output, int count, int samplingRate);
		void _mixNormal(float* output, int count, double step, float gain, float gainStep);
		void _mixStream(float* output, int count, double step, float gain, float gainStep);

	};

}
#endif
#endif
