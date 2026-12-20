/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#define __HL_INCLUDE_PLATFORM_HEADERS
#include <hltypes/hplatform.h>
#include <atomic>
#include <stdio.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <hltypes/harray.h>
#include <hltypes/hlog.h>
#include <hltypes/hstring.h>
#include <hltypes/hversion.h>

#include "xal/AudioManager.h"
#include "xal/xal.h"

#include "audiosystems/NoAudio/NoAudio_AudioManager.h"
#include "version.h"
#ifdef _AAUDIO
#include "audiosystems/AAudio/AAudio_AudioManager.h"
#endif
#ifdef _COREAUDIO
#include "audiosystems/CoreAudio/CoreAudio_AudioManager.h"
#endif
#ifdef _DIRECTSOUND
#include "audiosystems/DirectSound/DirectSound_AudioManager.h"
#endif
#ifdef _OPENAL
#include "audiosystems/OpenAL/OpenAL_AudioManager.h"
#endif
#ifdef _SDL
#include "audiosystems/SDL/SDL_AudioManager.h"
#endif

#ifdef _WIN32
	#ifdef _DIRECTSOUND
		#define AS_INTERNAL_DEFAULT AudioSystemType::DirectSound
	#elif defined(_SDL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::SDL
	#elif defined(_OPENAL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::OpenAL
	#else
		#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
	#endif
#elif defined(__APPLE__) && !defined(_IOS)
	#ifdef _COREAUDIO
		#define AS_INTERNAL_DEFAULT AudioSystemType::CoreAudio
	#elif defined(_SDL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::SDL
	#elif defined(_OPENAL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::OpenAL
	#else
		#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
	#endif
#elif defined(__APPLE__) && defined(_IOS)
	#ifdef _COREAUDIO
		#define AS_INTERNAL_DEFAULT AudioSystemType::CoreAudio
	#elif defined(_OPENAL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::OpenAL
	#else
		#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
	#endif
#elif defined(__ANDROID__)
	#ifdef _AAUDIO
		#define AS_INTERNAL_DEFAULT AudioSystemType::AAudio
	#elif defined(_OPENAL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::OpenAL
	#else
		#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
	#endif
#elif defined(_UNIX)
	#ifdef _SDL
		#define AS_INTERNAL_DEFAULT AudioSystemType::SDL
	#elif defined(_OPENAL)
		#define AS_INTERNAL_DEFAULT AudioSystemType::OpenAL
	#else
		#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
	#endif
#else
	#define AS_INTERNAL_DEFAULT AudioSystemType::Disabled
#endif

namespace xal
{
	const hstr logTag = "xal";
	const hversion version(VERSION_MAJOR, VERSION_MINOR, VERSION_REVISION);

	static hstr defaultLocalization = "";
	static hstr localization = "";
	static std::atomic<bool> lowLatency(false);
	static harray<hstr> supportedLocalizations;

	void init(AudioSystemType type, void* backendId, bool threaded, float updateTime, chstr deviceName)
	{
		hlog::write(logTag, "Initializing XAL: " + version.toString());
		if (type == AudioSystemType::Default)
		{
			type = AS_INTERNAL_DEFAULT;
		}
		if (type == AudioSystemType::Disabled)
		{
			xal::manager = new NoAudio_AudioManager(backendId, threaded, updateTime, deviceName);
			hlog::write(logTag, "Audio is disabled.");
			// threading is required for data clean-up
			xal::manager->init();
			return;
		}
#ifdef _AAUDIO
		if (type == AudioSystemType::AAudio)
		{
			xal::manager = new AAudio_AudioManager(backendId, threaded, updateTime, deviceName);
		}
#endif
#ifdef _COREAUDIO
		if (type == AudioSystemType::CoreAudio)
		{
			xal::manager = new CoreAudio_AudioManager(backendId, threaded, updateTime, deviceName);
		}
#endif
#ifdef _DIRECTSOUND
		if (type == AudioSystemType::DirectSound)
		{
			xal::manager = new DirectSound_AudioManager(backendId, threaded, updateTime, deviceName);
		}
#endif
#ifdef _OPENAL
		if (type == AudioSystemType::OpenAL)
		{
			xal::manager = new OpenAL_AudioManager(backendId, threaded, updateTime, deviceName);
		}
#endif
#ifdef _SDL
		if (type == AudioSystemType::SDL)
		{
			xal::manager = new SDL_AudioManager(backendId, threaded, updateTime, deviceName);
		}
#endif
		if (xal::manager == nullptr)
		{
			hlog::warn(logTag, "Could not create given audio system!");
			xal::manager = new NoAudio_AudioManager(backendId, threaded, updateTime, deviceName);
			hlog::warn(logTag, "Audio is disabled.");
			// threading is required for data clean-up
			xal::manager->init();
			return;
		}
		hlog::write(logTag, "Audio system created: " + xal::manager->getName());
		// actually starts threading
		xal::manager->init();
	}
	
	void destroy()
	{
		if (xal::manager != nullptr)
		{
			hlog::write(logTag, "Destroying XAL.");
			xal::manager->clear();
			delete xal::manager;
			xal::manager = nullptr;
		}
	}
	
	bool hasAudioSystem(AudioSystemType type)
	{
#ifdef _AAUDIO
		if (type == AudioSystemType::AAudio)
		{
			return true;
		}
#endif
#ifdef _COREAUDIO
		if (type == AudioSystemType::CoreAudio)
		{
			return true;
		}
#endif
#ifdef _DIRECTSOUND
		if (type == AudioSystemType::DirectSound)
		{
			return true;
		}
#endif
#ifdef _OPENAL
		if (type == AudioSystemType::OpenAL)
		{
			return true;
		}
#endif
#ifdef _SDL
		if (type == AudioSystemType::SDL)
		{
			return true;
		}
#endif
		if (type == AudioSystemType::Disabled)
		{
			return true;
		}
		return false;
	}

	hstr getDefaultLocalization()
	{
		return defaultLocalization;
	}

	void setDefaultLocalization(chstr value)
	{
		if (defaultLocalization != value)
		{
			defaultLocalization = value;
			if (xal::manager != nullptr)
			{
				xal::manager->reloadLocalizedSounds();
			}
		}
	}

	hstr getLocalization()
	{
		return localization;
	}

	void setLocalization(chstr value)
	{
		hlog::write(logTag, "Setting localization to: " + value);
		hstr previousLocalization = localization;
		if (supportedLocalizations.size() > 0 && !supportedLocalizations.has(value) && value != defaultLocalization)
		{
			hlog::warnf(logTag, "Localization '%s' not supported, defaulting back to '%s'.", value.cStr(), defaultLocalization.cStr());
			localization = defaultLocalization;
		}
		else
		{
			localization = value;
		}
		if (previousLocalization != localization && xal::manager != nullptr)
		{
			xal::manager->reloadLocalizedSounds();
		}
	}

	harray<hstr> getSupportedLocalizations()
	{
		return supportedLocalizations;
	}

	void setSupportedLocalizations(const harray<hstr>& value)
	{
		supportedLocalizations = value;
	}

	bool isLowLatency()
	{
		return lowLatency;
	}

	void setLowLatency(bool value)
	{
		if (lowLatency != value)
		{
			hlog::write(logTag, hstr("Setting low latency to: ") + (value ? "on" : "off"));
			lowLatency = value;
		}
	}

}
