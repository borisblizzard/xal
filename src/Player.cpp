/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/hlog.h>
#include <hltypes/hltypesUtil.h>

#include "xal/AudioManager.h"
#include "xal/Category.h"
#include "xal/Player.h"
#include "xal/Sound.h"
#include "xal/xal.h"

#include "Buffer.h"
#include "Source.h"
#include "Utility.h"

namespace xal
{
	Player::Player(Sound* sound) :
		sound(sound),
		buffer(sound->buffer)
	{
		if (this->buffer->isStreamed()) // streamed buffers cannot be shared
		{
			this->buffer = xal::manager->_createBuffer(this->sound);
		}
	}

	Player::~Player()
	{
		std::scoped_lock lock(this->asyncPlayMutex);
		this->asyncPlayQueued = false;
		if (this->buffer->isStreamed()) // this buffer was created internally
		{
			xal::manager->_destroyBuffer(this->buffer);
		}
	}

	float Player::getGain()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_getGain();
	}

	float Player::_getGain() const
	{
		return this->gain;
	}

	void Player::setGain(float value)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_setGain(value);
	}

	void Player::_setGain(float value)
	{
		this->gain = std::clamp(value, 0.0f, 1.0f);
		this->_systemUpdateGain();
	}

	float Player::getPitch()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_getPitch();
	}

	float Player::_getPitch() const
	{
		return this->pitch;
	}

	void Player::setPitch(float value)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_setPitch(value);
	}

	void Player::_setPitch(float value)
	{
		this->pitch = std::clamp(value, 0.01f, 100.0f);
		this->_systemUpdatePitch();
	}

	float Player::getTimePosition()
	{
		return ((float)this->getSamplePosition() / this->buffer->getSamplingRate());
	}

	unsigned int Player::getSamplePosition()
	{
		std::scoped_lock lock(xal::manager->mutex);
		unsigned int position = this->_systemGetBufferPosition();
		if (this->sound->isStreamed() && this->_systemNeedsStreamedBufferPositionCorrection())
		{
			// corrects position by using number of processed bytes (circular)
			position = (position + (STREAM_BUFFER_COUNT - this->bufferIndex) * STREAM_BUFFER_SIZE) % STREAM_BUFFER;
			// adds streamed processed byte count
			position += this->processedByteCount;
		}
		position = hlimitUpper(position, (unsigned int)this->sound->getSize());
		return (unsigned int)(position / (this->buffer->getChannels() * this->buffer->getBitsPerSample() * 0.125f));
	}

	hstr Player::getName() const
	{
		return this->sound->getName();
	}

	hstr Player::getFilename() const
	{
		return this->sound->getFilename();
	}

	float Player::getDuration() const
	{
		return this->buffer->getDuration();
	}
	
	int Player::getSize() const
	{
		return this->buffer->getSize();
	}

	int Player::getBufferSize() const
	{
		if (this->buffer->isStreamed())
		{
			return (int)this->buffer->getStream().size();
		}
		return this->buffer->getSize();
	}

	float Player::getBufferIdleTime() const
	{
		return this->buffer->getIdleTime();
	}
	
	int Player::getSourceSize() const
	{
		Source* source = this->buffer->getSource();
		if (source == nullptr) // a Sound that was created from raw PCM data has no Source
		{
			return 0;
		}
		return source->getRamSize();
	}

	bool Player::isPlaying()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return (!this->_isFadingOut() && this->_isPlaying());
	}

	bool Player::_isPlaying()
	{
		if (this->_systemIsPlaying())
		{
			return true;
		}
		std::scoped_lock lock(this->asyncPlayMutex);
		return this->asyncPlayQueued;
	}

	bool Player::isPaused()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isPaused();
	}

	bool Player::_isPaused() const
	{
		return (this->paused && !this->_isFading());
	}
	
	bool Player::isFading()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isFading();
	}

	bool Player::_isFading() const
	{
		return (this->fadeSpeed != 0.0f);
	}

	bool Player::isFadingIn()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isFadingIn();
	}

	bool Player::_isFadingIn() const
	{
		return (this->fadeSpeed > 0.0f);
	}

	bool Player::isFadingOut()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isFadingOut();
	}

	bool Player::_isFadingOut() const
	{
		return (this->fadeSpeed < 0.0f);
	}
	
	Category* Player::getCategory() const
	{
		return this->sound->getCategory();
	}

	bool Player::isAsyncPlayQueued()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isAsyncPlayQueued();
	}

	bool Player::_isAsyncPlayQueued()
	{
		if (!this->buffer->isStreamed() && !this->buffer->isLoaded())
		{
			return false;
		}
		std::scoped_lock lock(this->asyncPlayMutex);
		return this->asyncPlayQueued;
	}

	void Player::_update(float timeDelta)
	{
		if (this->_isPlaying())
		{
			this->buffer->keepLoaded();
			if (this->playDelay > 0.0f && !xal::manager->isSuspended()) // a delayed playback start is queued (that counts as playing), the delay is held while the audio is suspended
			{
				this->playDelay -= timeDelta;
			}
			if (!this->sound->isStreamed())
			{
				if (this->_systemIsPlaying()) // a queued async play counts as playing, but the audio-system has nothing to update yet
				{
					this->_systemUpdateNormal();
				}
			}
			else if (!this->_isAsyncPlayQueued()) // would cause the sound to stop
			{
				this->processedByteCount += this->_systemUpdateStream();
				int soundSize = this->sound->getSize();
				if (soundSize > 0 && this->looping && this->processedByteCount >= soundSize)
				{
					this->processedByteCount %= soundSize;
				}
			}
		}
		else if (this->paused)
		{
			this->buffer->keepLoaded();
		}
		if (this->_isFading())
		{
			this->fadeTime += this->fadeSpeed * timeDelta;
			if (this->fadeTime >= 1.0f && this->fadeSpeed > 0.0f)
			{
				this->_systemUpdateGain();
				this->fadeTime = 1.0f;
				this->fadeSpeed = 0.0f;
			}
			else if (this->fadeTime <= 0.0f && this->fadeSpeed < 0.0f)
			{
				this->fadeTime = 0.0f;
				this->fadeSpeed = 0.0f;
				if (!this->paused)
				{
					this->_stop();
					return;
				}
				this->_pause();
			}
			else
			{
				this->_systemUpdateGain();
			}
		}
	}

	void Player::play(float fadeTime, bool looping, float offset, float delay)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_play(fadeTime, looping, offset, delay);
	}

	void Player::playAsync(float fadeTime, bool looping, float offset, float delay)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_playAsync(fadeTime, looping, offset, delay);
	}

	void Player::stop(float fadeTime)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_stop(fadeTime);
	}

	void Player::pause(float fadeTime)
	{
		std::scoped_lock lock(xal::manager->mutex);
		// this can't be done in _pause(), because the suspension itself uses it to pause the Players that it resumes later
		if (xal::manager->isSuspended() && xal::manager->suspendedPlayers.has(this))
		{
			// the Player would be played again once the audio is resumed, but now it has to stay paused
			xal::manager->suspendedPlayers -= this;
			if (!this->paused)
			{
				// play() was called during the suspension and nothing is playing yet so there is nothing that could be paused, the playback is started the way it was requested when the Player is unpaused
				this->paused = true;
				this->playPending = true;
				std::scoped_lock asyncLock(this->asyncPlayMutex);
				this->asyncPlayQueued = false;
				return;
			}
		}
		this->_pause(fadeTime);
	}
	
	void Player::_play(float fadeTime, bool looping, float offset, float delay)
	{
		if (!xal::manager->isEnabled())
		{
			return;
		}
		if (xal::manager->isSuspended())
		{
			if (!xal::manager->suspendedPlayers.has(this))
			{
				xal::manager->suspendedPlayers += this;
				if (!this->paused)
				{
					this->looping = looping;
					this->playOffset = offset;
				}
				if (!this->playPending)
				{
					this->playDelay = delay;
				}
			}
			return;
		}
		if (this->playPending)
		{
			// the Player was paused before the playback that it had queued actually started so there is nothing to resume, the playback is started the way it was requested
			this->playPending = false;
			this->paused = false;
			looping = this->looping;
			offset = this->playOffset;
			delay = this->playDelay;
		}
		if (delay > 0.0f && !this->_systemIsPlaying())
		{
			// the Sound is loaded right away like with every other play and only the start is queued
			this->buffer->prepare();
			this->_playAsync(fadeTime, looping, offset, delay);
			return;
		}
		this->playDelay = 0.0f;
		int startOffset = 0;
		if (offset > 0.0f && !this->paused && !this->_isFading() && !this->_systemIsPlaying())
		{
			startOffset = this->_calcStartOffset(offset, looping);
			if (startOffset < 0) // the Sound would have already finished playing
			{
				std::scoped_lock lock(this->asyncPlayMutex);
				this->asyncPlayQueued = false;
				return;
			}
		}
		if (!this->_systemPreparePlay())
		{
			return;
		}
		if (!this->paused)
		{
			this->looping = looping;
		}
		bool alreadyFading = this->_isFading();
		if (!alreadyFading && !this->_systemIsPlaying())
		{
			this->buffer->prepare();
			if (!this->paused)
			{
				this->startOffset = startOffset;
				if (this->startOffset > 0 && this->sound->isStreamed())
				{
					// streamed data is skipped in the Source so audio-systems only have to apply the offset to non-streamed Sounds
					this->startOffset = this->buffer->skip(this->startOffset);
					this->processedByteCount = this->startOffset;
				}
			}
			this->_systemPrepareBuffer();
			if (this->paused)
			{
				this->_systemSetOffset(this->offset);
			}
			this->buffer->bind(this, this->paused);
		}
		if (fadeTime > 0.0f)
		{
			this->fadeSpeed = 1.0f / fadeTime;
		}
		else
		{
			this->fadeTime = 1.0f;
			this->fadeSpeed = 0.0f;
		}
		this->_systemUpdateGain();
		this->_systemUpdatePitch();
		if (!alreadyFading)
		{
			this->_systemPlay();
		}
		this->paused = false;
		std::scoped_lock lock(this->asyncPlayMutex);
		this->asyncPlayQueued = false;
	}

	void Player::_playAsync(float fadeTime, bool looping, float offset, float delay)
	{
		if (!xal::manager->isEnabled())
		{
			return;
		}
		if (this->_systemIsPlaying())
		{
			// the Sound is already loaded and playing (e.g. it's fading out) so nothing has to be queued and this is the same as a normal play
			this->_play(fadeTime, looping, offset, delay);
			return;
		}
		if (!this->paused)
		{
			this->looping = looping;
			this->playOffset = offset;
		}
		if (!this->playPending) // a playback start that was paused keeps the rest of its delay
		{
			this->playDelay = delay;
		}
		// the fade-in is started by _play() once the Sound actually starts playing, a fade that runs before that would prevent the Sound from being started
		this->playFadeTime = fadeTime;
		this->fadeSpeed = 0.0f;
		if (!this->buffer->isStreamed())
		{
			this->buffer->prepareAsync();
		}
		std::scoped_lock lock(this->asyncPlayMutex);
		this->asyncPlayQueued = true;
	}

	void Player::_stop(float fadeTime)
	{
		if (xal::manager->isSuspended() && xal::manager->suspendedPlayers.has(this))
		{
			xal::manager->suspendedPlayers -= this;
		}
		this->paused = false;
		this->playPending = false;
		this->_stopSound(fadeTime);
		this->offset = 0.0f;
		this->processedByteCount = 0;
	}

	void Player::_pause(float fadeTime)
	{
		if (!this->_isPlaying() && !this->paused)
		{
			hlog::warn(logTag, "Player cannot be paused, it's not playing: " + this->getName());
			return;
		}
		if (!this->paused && !this->_systemIsPlaying())
		{
			// only an async or delayed play is queued and the audio-system isn't playing yet so there is nothing that could be paused there, the playback is started when the Player is unpaused
			this->paused = true;
			this->playPending = true;
			std::scoped_lock lock(this->asyncPlayMutex);
			this->asyncPlayQueued = false;
			return;
		}
		this->paused = true;
		this->_stopSound(fadeTime);
	}

	float Player::_calcGain() const
	{
		float result = this->gain * this->sound->getCategory()->_getGain() * xal::manager->_getGlobalGain();
		if (this->_isFading())
		{
			result *= this->fadeTime;
		}
		return std::clamp(result, 0.0f, 1.0f);
	}

	int Player::_calcStartOffset(float offset, bool looping)
	{
		int size = this->buffer->getSize();
		int frameSize = this->buffer->getChannels() * this->buffer->getBitsPerSample() / 8;
		int64_t result = (int64_t)(offset * this->buffer->getSamplingRate()) * frameSize;
		if (result >= size)
		{
			if (!looping || size <= 0)
			{
				return -1;
			}
			result %= size;
		}
		return (int)result;
	}

	void Player::_stopSound(float fadeTime)
	{
		{
			std::scoped_lock lock(this->asyncPlayMutex);
			this->asyncPlayQueued = false;
		}
		if (!this->playPending) // a playback start that was paused keeps the rest of its delay
		{
			this->playDelay = 0.0f;
		}
		if (fadeTime > 0.0f && this->_systemIsPlaying()) // if the audio-system isn't playing (e.g. the Player is paused), there is nothing to fade out and the stop must not be delayed
		{
			this->fadeSpeed = -1.0f / fadeTime;
			return;
		}
		this->offset = this->_systemGetOffset();
		this->processedByteCount += this->_systemStop();
		if (!this->paused)
		{
			this->startOffset = 0;
		}
		int soundSize = this->sound->getSize();
		if (soundSize > 0 && this->sound->isStreamed() && this->looping && this->processedByteCount >= soundSize)
		{
			this->processedByteCount %= soundSize;
		}
		this->buffer->unbind(this, this->paused);
		this->fadeTime = 0.0f;
		this->fadeSpeed = 0.0f;
	}

}
