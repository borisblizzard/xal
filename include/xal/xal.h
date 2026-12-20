/// @file
/// 
/// @copyright This program is free software; you can redistribute it and/or modify it under
/// the terms of the BSD license: http://opensource.org/licenses/BSD-3-Clause

#ifndef XAL_H
#define XAL_H

#include <hltypes/harray.h>
#include <hltypes/henum.h>
#include <hltypes/hstring.h>
#include <hltypes/hversion.h>

#include "xal/xalExport.h"

namespace xal
{
	/// @brief Used for logging display.
	xalExport extern const hstr logTag;
	/// @brief Version.
	xalExport extern const hversion version;

	/// @brief Defines how audio sources should be handled.
	HL_ENUM_CLASS_PREFIX_DECLARE(xalExport, AudioSystemType,
	(
		/// @note The OS-default can be different depending on how XAL was compiled.
		Default,
		/// @brief No audio.
		(Disabled, "No-Audio"),
		/// @brief Use AAudio.
		AAudio,
		/// @brief Use Core Audio.
		CoreAudio,
		/// @brief Use DirectSound.
		DirectSound,
		/// @brief Use OpenAL.
		OpenAL,
		/// @brief Use SDL audio.
		(SDL, "SDL-Audio")
	));

	/// @brief Initializes XAL.
	/// @param[in] type Type of the audio-system.
	/// @param[in] backendId Special system backend ID needed by some audio systems.
	/// @param[in] threaded Whether update should be handled in a separate thread.
	/// @param[in] updateTime How much time should pass between updates when "threaded" is enabled.
	/// @param[in] deviceName Required by some audio systems.
	/// @note On Win32, backendId is the window handle. On Android, backendId is a pointer to the JavaVM.
	xalFnExport void init(AudioSystemType type, void* backendId, bool threaded = true, float updateTime = 0.01f, chstr deviceName = "");
	/// @brief Destroys XAL.
	xalFnExport void destroy();
	/// @brief Checks if XAL was compiled with a given audio-system available.
	/// @param[in] type Type of the audio-system.
	/// @return True if XAL was compiled with a given audio-system.
	xalFnExport bool hasAudioSystem(AudioSystemType type);
	/// @brief Gets the localization of which localized Sounds use the audio file when they have none for the current localization.
	/// @return The default localization.
	xalFnExport hstr getDefaultLocalization();
	/// @brief Sets the localization of which localized Sounds use the audio file when they have none for the current localization.
	/// @param[in] value The default localization.
	/// @note Every localized Sound that uses another audio file because of this is stopped and gets the data of the new file according to the BufferMode of its Category.
	/// @note The value is independent of init() and destroy(), it can be set before init().
	/// @see AudioManager::createSoundsFromPath
	xalFnExport void setDefaultLocalization(chstr value);
	/// @brief Gets the localization of the localized Sounds.
	/// @return The localization.
	xalFnExport hstr getLocalization();
	/// @brief Sets the localization of the localized Sounds.
	/// @param[in] value The localization.
	/// @note If there are supported localizations and value is neither one of them nor the default localization, the default localization is set instead.
	/// @note Every localized Sound that uses another audio file because of this is stopped and gets the data of the new file according to the BufferMode of its Category.
	/// @note The value is independent of init() and destroy(), it can be set before init().
	/// @see AudioManager::createSoundsFromPath
	xalFnExport void setLocalization(chstr value);
	/// @brief Gets the localizations whose directories hold localized Sounds.
	/// @return The supported localizations.
	xalFnExport harray<hstr> getSupportedLocalizations();
	/// @brief Sets the localizations whose directories hold localized Sounds.
	/// @param[in] value The supported localizations.
	/// @note Without supported localizations there are no localized Sounds and every localization can be set.
	/// @note Only the Sounds created afterwards and the following calls of setLocalization() use the new value.
	/// @note The value is independent of init() and destroy(), it can be set before init().
	/// @see AudioManager::createSoundsFromPath
	xalFnExport void setSupportedLocalizations(const harray<hstr>& value);
	/// @brief Checks whether the audio output is opened with low latency.
	/// @return True if the audio output is opened with low latency.
	xalFnExport bool isLowLatency();
	/// @brief Sets whether the audio output is opened with low latency.
	/// @param[in] value Whether the audio output is opened with low latency.
	/// @note Only AAudio uses it. A change opens the output again during the next update, which interrupts the playback for a moment.
	/// @note After a few seconds of silence, the output can need longer to start again with low latency than without it.
	/// @note The value is independent of init() and destroy(), it can be set before init().
	xalFnExport void setLowLatency(bool value);

}

#endif
