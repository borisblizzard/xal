/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#include <hltypes/hexception.h>
#include <hltypes/hstring.h>

#include "xal/AudioManager.h"
#include "xal/Category.h"
#include "xal/Player.h"

namespace xal
{
	Category::Category(chstr name, const BufferMode& bufferMode, const SourceMode& sourceMode) :
		name(name),
		bufferMode(bufferMode),
		sourceMode(sourceMode)
	{
	}

	float Category::getGain()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_getGain();
	}

	float Category::_getGain() const
	{
		float result = this->gain;
		if (this->_isGainFading())
		{
			result += (this->gainFadeTarget - this->gain) * this->gainFadeTime;
		}
		return result;
	}

	void Category::setGain(float value)
	{
		std::scoped_lock lock(xal::manager->mutex);
		this->_setGain(value);
	}

	void Category::_setGain(float value)
	{
		this->gain = value;
		this->gainFadeTarget = -1.0f;
		this->gainFadeSpeed = -1.0f;
		this->gainFadeTime = 0.0f;
		for (Player* player : xal::manager->players)
		{
			player->_systemUpdateGain();
		}
	}

	bool Category::isStreamed() const
	{
		return (this->bufferMode == BufferMode::Streamed);
	}

	bool Category::isMemoryManaged() const
	{
		return (this->bufferMode == BufferMode::Managed);
	}

	bool Category::isGainFading()
	{
		std::scoped_lock lock(xal::manager->mutex);
		return this->_isGainFading();
	}

	bool Category::_isGainFading() const
	{
		return (this->gainFadeTarget >= 0.0f && this->gainFadeSpeed > 0.0f);
	}

	void Category::fadeGain(float gainTarget, float fadeTime)
	{
		if (fadeTime > 0.0f)
		{
			std::scoped_lock lock(xal::manager->mutex);
			this->gainFadeTarget = std::clamp(gainTarget, 0.0f, 1.0f);
			this->gainFadeTime = 0.0f;
			this->gainFadeSpeed = 1.0f / fadeTime;
		}
	}

	void Category::_update(float timeDelta)
	{
		if (timeDelta > 0.0f && this->_isGainFading())
		{
			this->gainFadeTime += this->gainFadeSpeed * timeDelta;
			if (this->gainFadeTime >= 1.0f)
			{
				this->gain = this->gainFadeTarget;
				this->gainFadeTarget = -1.0f;
				this->gainFadeSpeed = -1.0f;
				this->gainFadeTime = 0.0f;
			}
		}
	}

}
