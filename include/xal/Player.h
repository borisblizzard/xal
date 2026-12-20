/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_PLAYER_H
#define XAL_PLAYER_H

#include <mutex>

#include <hltypes/hltypesUtil.h>
#include <hltypes/hstring.h>

#include "xal/xalExport.h"

namespace xal
{
	class AudioManager;
	class Buffer;
	class Category;
	class Sound;

	/// @brief Provides audio playback functionality.
	class xalExport Player
	{
	public:
		friend class AudioManager;
		friend class Category;

		/// @return Gets gain at which the Sound is played.
		float getGain(); // volatile
		/// @brief Sets gain at which the Sound is played.
		void setGain(float value);
		/// @return Gets pitch multiplier.
		float getPitch(); // volatile
		/// @brief Sets pitch multiplier.
		void setPitch(float value);
		/// @return Gets associated Sound object.
		HL_DEFINE_GET(Sound*, sound, Sound);
		/// @return Gets name of the Sound.
		hstr getName() const;
		/// @return Gets filename of the Sound.
		hstr getFilename() const;
		/// @return Gets duration of the Sound.
		float getDuration() const;
		/// @return Gets byte-size of the Sound.
		int getSize() const;
		/// @return Gets buffer-size in bytes of the Sound.
		int getBufferSize() const;
		/// @return Gets Buffer's idle time
		float getBufferIdleTime() const;
		/// @return Gets byte-size of the Sound's source file.
		int getSourceSize() const;
		/// @return Gets time position of the playback.
		float getTimePosition(); // volatile
		/// @return Gets sample position of the playback.
		unsigned int getSamplePosition(); // volatile
		/// @return Gets Sound's category.
		Category* getCategory() const;
		
		/// @return True if the Sound is playing.
		/// @note This is false if the Sound is fading out even tough it is still "playing".
		bool isPlaying(); // volatile
		/// @return True if the Sound is queued to play asynchronously.
		bool isAsyncPlayQueued(); // volatile
		/// @return True if the Sound is paused.
		/// @note This is only true if the Sound isn't playing at all (and not fading).
		bool isPaused(); // volatile
		/// @return True if the Sound is fading in or out.
		bool isFading(); // volatile
		/// @return True if the Sound is fading in.
		bool isFadingIn(); // volatile
		/// @return True if the Sound is fading out.
		bool isFadingOut(); // volatile
		/// @return True if the Sound is looping.
		HL_DEFINE_IS(looping, Looping);

		/// @brief Starts playing the Sound.
		/// @param[in] fadeTime How long to fade-in the Sound.
		/// @param[in] looping Whether the Sound should be looped once it is done playing.
		/// @param[in] offset Time position in seconds from which the Sound starts playing.
		/// @param[in] delay Time in seconds after which the Sound starts playing.
		/// @note Ignored if the Sound is already playing. Prevents pause/stop without pausing/stopping the Sound if called during fade-out.
		/// @note The offset is ignored when a paused Sound is resumed. A looping Sound wraps the offset around while a non-looping Sound isn't played at all if the offset is beyond its duration.
		/// @note With a delay the Sound is loaded right away and the playback start is queued like with playAsync(). The delay is ignored if the Sound is already playing.
		void play(float fadeTime = 0.0f, bool looping = false, float offset = 0.0f, float delay = 0.0f);
		/// @brief Starts playing the Sound asynchronously.
		/// @param[in] fadeTime How long to fade-in the Sound.
		/// @param[in] looping Whether the Sound should be looped once it is done playing.
		/// @param[in] offset Time position in seconds from which the Sound starts playing.
		/// @param[in] delay Time in seconds after which the Sound starts playing.
		/// @note Ignored if the Sound is already playing. Prevents pause/stop without pausing/stopping the Sound if called during fade-out.
		/// @note The offset is applied when the playback actually starts, the time spent loading isn't added to it.
		/// @note The delay runs while the Sound is loading, but not while the audio is suspended or the Player is paused. If the loading takes longer, the playback starts once the Sound is loaded.
		/// @note If the audio is suspended or the Player is paused before the playback actually starts, the playback starts the same way later (after the audio is resumed or when the Player is unpaused).
		/// @see play
		void playAsync(float fadeTime = 0.0f, bool looping = false, float offset = 0.0f, float delay = 0.0f);
		/// @brief Stops the Sound completely.
		/// @param[in] fadeTime How long to fade-out the Sound.
		/// @note The fade-out is only done if the Sound is actually playing, otherwise (e.g. if it's paused) it's stopped immediately.
		void stop(float fadeTime = 0.0f);
		/// @brief Pauses the Sound completely.
		/// @param[in] fadeTime How long to fade-out the Sound.
		/// @note Unpause the Sound with play().
		/// @note The fade-out is only done if the Sound is actually playing.
		/// @note If the audio is suspended, the Sound stays paused when the audio is resumed.
		/// @see play
		void pause(float fadeTime = 0.0f);

	protected:
		/// @brief The gain at which the Sound is played.
		/// @note In general "gain" is not the same as "volume".
		float gain = 1.0f;
		/// @brief The pitch multiplier.
		float pitch = 1.0f;
		/// @brief Whether the Sound is paused.
		/// @note This is true while the Sound is still fading out.
		bool paused = false;
		/// @brief Whether the Sound is played in a looped manner.
		bool looping = false;
		/// @brief How quickly fading is done.
		float fadeSpeed = 0.0f;
		/// @brief How long fading is progressing.
		float fadeTime = 0.0f;
		/// @brief How far the buffer is offset.
		/// @note Different meaning and behavior depending on implementation.
		float offset = 0.0f; // TODO - should be removed?
		/// @brief The Sound to be played.
		Sound* sound = nullptr;
		/// @brief The Buffer used for feeding the audio-system with audio data.
		Buffer* buffer = nullptr;
		/// @brief The index of the current stream-buffer.
		/// @note Used usually only with streamed Sounds.
		int bufferIndex = 0;
		/// @brief How many bytes have been processed during the last update.
		int processedByteCount = 0;
		/// @brief Frame-aligned byte offset within the Sound's data at which the current playback started.
		/// @note Streamed Sounds skip this data in the Source already. Audio-systems apply it to non-streamed Sounds and add it to the buffer position where required.
		int startOffset = 0;
		/// @brief Time offset in seconds for a playback start that was deferred (async, delayed or while suspended).
		float playOffset = 0.0f;
		/// @brief Fade-in time in seconds for a playback start that was deferred (async or delayed).
		/// @note The fade-in must not start before the playback does.
		float playFadeTime = 0.0f;
		/// @brief Time in seconds that is left until a delayed playback start.
		/// @note It only runs down while the playback start is queued and the audio isn't suspended.
		float playDelay = 0.0f;
		/// @brief Whether the Player was paused while its playback start was still deferred (async, delayed or while suspended).
		/// @note Unpausing such a Player starts the playback the way it was requested instead of resuming it.
		bool playPending = false;
		/// @brief How long this Player has been idle.
		/// @note Used for memory cleaning.
		float idleTime = 0.0f;
		/// @brief Flag whether async or delayed playing was queued.
		bool asyncPlayQueued = false;
		/// @brief Mutex for access of async playing flag.
		std::mutex asyncPlayMutex;

		/// @brief Constructor.
		/// @param[in] sound The Sound to play.
		Player(Sound* sound);
		/// @brief Destructor.
		virtual ~Player();

		/// @note This method is not thread-safe and is for internal usage only.
		float _getGain() const;
		/// @note This method is not thread-safe and is for internal usage only.
		void _setGain(float value);
		/// @note This method is not thread-safe and is for internal usage only.
		float _getPitch() const;
		/// @note This method is not thread-safe and is for internal usage only.
		void _setPitch(float value);
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isPlaying(); // volatile
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isPaused() const;
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isFading() const;
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isFadingIn() const;
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isFadingOut() const;
		/// @note This method is not thread-safe and is for internal usage only.
		bool _isAsyncPlayQueued(); // volatile

		/// @brief Updates the Player.
		/// @param[in] timeDelta Time since the last update.
		/// @note This method is not thread-safe and is for internal usage only.
		virtual void _update(float timeDelta);

		/// @note This method is not thread-safe and is for internal usage only.
		void _play(float fadeTime = 0.0f, bool looping = false, float offset = 0.0f, float delay = 0.0f);
		/// @note This method is not thread-safe and is for internal usage only.
		void _playAsync(float fadeTime = 0.0f, bool looping = false, float offset = 0.0f, float delay = 0.0f);
		/// @note This method is not thread-safe and is for internal usage only.
		void _stop(float fadeTime = 0.0f);
		/// @note This method is not thread-safe and is for internal usage only.
		void _pause(float fadeTime = 0.0f);

		/// @return The current gain for the Sound depending on global gain, category gain and Player gain.
		float _calcGain() const;
		/// @param[in] offset Time offset in seconds.
		/// @param[in] looping Whether the Sound is played looped.
		/// @return Frame-aligned byte offset within the Sound's data or -1 if a non-looping Sound would have already finished playing.
		int _calcStartOffset(float offset, bool looping);

		/// @brief Whether the Sound is actually playing.
		/// @note This is implemented by the audio-system.
		virtual inline bool _systemIsPlaying() const { return false; }
		/// @brief Position of the playback buffer.
		/// @note This is implemented by the audio-system.
		/// @note This can be called at any time, even if the Sound was never played or was stopped.
		virtual inline unsigned int _systemGetBufferPosition() const { return 0; }
		/// @brief Whether this implementation needs to correct the streamed buffer position.
		/// @note This is implemented by the audio-system.
		virtual inline bool _systemNeedsStreamedBufferPositionCorrection() const { return true; }
		/// @brief Offset within the buffer.
		/// @note This is implemented by the audio-system.
		virtual inline float _systemGetOffset() const { return 0.0f; }
		/// @brief Sets offset within the buffer.
		/// @note This is implemented by the audio-system.
		virtual inline void _systemSetOffset(float value) { }
		/// @brief Prepares the Player for playback.
		/// @return True if successful.
		/// @note This is implemented by the audio-system.
		virtual inline bool _systemPreparePlay() { return true; }
		/// @brief Prepares the underlying Buffer for playback.
		/// @note This is implemented by the audio-system.
		virtual inline void _systemPrepareBuffer() { }
		/// @brief Releases what the audio-system keeps between playbacks that depends on the data of the Sound (e.g. its size or format).
		/// @note This is implemented by the audio-system.
		/// @note This is called for a stopped Player before its Sound gets the data of another audio file, e.g. a localized Sound when the localization changes.
		virtual inline void _systemReleaseData() { }
		/// @brief Updates the current gain of the Player in the audio-system.
		/// @note This is implemented by the audio-system.
		virtual inline void _systemUpdateGain() { }
		/// @brief Updates the current pitch of the Player in the audio-system.
		/// @note This is implemented by the audio-system.
		virtual inline void _systemUpdatePitch() { }
		/// @brief Starts playback in the audio-system.
		/// @note This is implemented by the audio-system.
		virtual inline void _systemPlay() { }
		/// @brief Stops playback in the audio-system.
		/// @return How many bytes have been played since the last update.
		/// @note This is implemented by the audio-system.
		/// @note If "paused" is set, the playback is only paused. A paused Player can be stopped as well and then everything that is still queued in the audio-system has to be released.
		virtual inline int _systemStop() { return 0; }
		/// @brief Updates non-streaming processing in non-streamed Sounds.
		/// @note This is implemented by the audio-system.
		/// @note This is only called while the audio-system is playing.
		virtual inline void _systemUpdateNormal() { }
		/// @brief Updates streaming processing in streamed Sounds.
		/// @return How many bytes have been played since the last update.
		/// @note This is implemented by the audio-system.
		virtual inline int _systemUpdateStream() { return 0; }

	private:
		/// @brief Internal implementation for actually stopping the playback.
		void _stopSound(float fadeTime = 0.0f);

	};

}
#endif
